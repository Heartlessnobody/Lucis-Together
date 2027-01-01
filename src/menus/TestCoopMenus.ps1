# Walks the added nodes in the built scripts against a small model of the game's pause counter and player switches.
param($Dir="$PSScriptRoot\out\build",[ValidateSet('Counter','Esc','Signal','Program')][string[]]$Only=@('Counter','Esc','Signal','Program'),$Seed=1,$Runs=300)
$ErrorActionPreference='Stop'
$original=@{main=436;mainmap=803;mainquest=325;mapphoto=663;pausemenu2=343;systemwindow=150}
$graphs=@{}
function Open-Graph($name){
  if($graphs[$name]){return $graphs[$name]}
  $x=[xml]::new(); $x.Load((Resolve-Path "$Dir\menuswfentry_$name.xml").Path); $nodes=@{}; $n=0
  foreach($o in $x.package.objects.ChildNodes){
    $pins=@{}; $values=@{}; $new=$n -ge $original[$name]; $type=$o.GetAttribute('type').Split('.')[-1]
    foreach($c in $o.SelectNodes('*|triInPorts_/*|triOutPorts_/*')){
      $pin=if($c.ParentNode -eq $o){$c.LocalName}else{$c.ParentNode.LocalName+'.'+$c.LocalName}
      $links=@($c.SelectNodes('connections_/reference')|ForEach-Object{[pscustomobject]@{Node=$_.GetAttribute('object');Pin=$_.GetAttribute('relativePath')}})
      if($links.Count){$pins[$pin]=$links}elseif(!$c.SelectSingleNode('*')){$values[$pin]=$c.InnerText}
    }
    $nodes[$o.GetAttribute('path')]=@{type=$type;pins=$pins;values=$values;new=$new;entry=$pins.ContainsKey('swfEntryEntity_')}; $n++
  }
  $graphs[$name]=@{nodes=$nodes;vars=@{};name=$name}; $graphs[$name]
}
function Reset-World { $script:slots=@{CATEGORY_BASE=$true;CATEGORY_CAMERA=$true}; $script:count=0; $script:other=$false; $script:shown=$false; $script:queue=@(); $script:now=0.0; $script:raises=0; $script:lowers=0; $script:closed=$true; $script:writes=[Collections.Generic.List[object]]::new(); $script:hits=[Collections.Generic.List[string]]::new(); foreach($g in $graphs.Values){$g.vars=@{}} }
function Test-Free { $script:slots.CATEGORY_BASE -and $script:slots.CATEGORY_CAMERA }
function Get-Paused { $script:other -or $script:count -gt 0 }
function Read-Pause { if($script:late){$script:shown}else{Get-Paused} }
function Add-Count($d){ $script:count+=$d; if($script:clamp -and $script:count -lt 0){$script:count=0} }
function Get-Value($g,$path,$pin){
  $n=$g.nodes[$path]
  switch($n.type){
    'SequenceActionGetPause' { return Read-Pause }
    'SequenceVariableBool' { return [bool]$g.vars[$path] }
    'SequenceVariableVector' { if($n.values.value_ -ne '0,0,0,7743629'){throw 'Unexpected vector read'}; return @([double]$script:session,0,0,7743629) }
    'SequenceConstVector' { return @($n.values.value_.Split(',')|ForEach-Object{[double]$_}) }
    'SequenceVariableFloat' { return [double]$g.vars[$path] }
    'SequenceOperatorAdd' { $p=$n.pins.in1_[0]; $q=$n.pins.in2_[0]; return (Get-Value $g $p.Node $p.Pin)+(Get-Value $g $q.Node $q.Pin) }
    'SequenceConversionFloatToVector' { return @(foreach($k in 'x_','y_','z_','w_'){ $p=$n.pins[$k][0]; Get-Value $g $p.Node $p.Pin }) }
    'SequenceConstFloat' { return [double]$n.values.value_ }
    'SequenceConversionVectorToFloat' { $p=$n.pins.v_[0]; $v=Get-Value $g $p.Node $p.Pin; return $v[@('x_','y_','z_','w_').IndexOf($pin)] }
    'SequenceOperatorCompare' { $p=$n.pins.in1_[0]; $q=$n.pins.in2_[0]; if($n.values.operator_ -eq 'EQUAL_EQUAL'){return (Get-Value $g $p.Node $p.Pin) -eq (Get-Value $g $q.Node $q.Pin)}; if($n.values.operator_ -ne 'GREATER_THAN'){throw 'Operator'}; return (Get-Value $g $p.Node $p.Pin) -gt (Get-Value $g $q.Node $q.Pin) }
    default { throw "Unmodelled value $($n.type)" }
  }
}
function Send-Pin($g,$path,$pin){ foreach($t in $g.nodes[$path].pins[$pin]){ Receive-Pin $g $t.Node $t.Pin } }
function Receive-Pin($g,$path,$pin){
  $n=$g.nodes[$path]; if(!$n){return}
  if($pin -eq 'closeMenu_' -and $n.type -eq 'SequenceActionMenuLogic' -and !$n.entry){ $script:hits.Add("$path|$pin"); if(!$script:closed){ $script:closed=$true; if(!$script:other){Add-Count -1} }; return }
  if(!$n.new -and $n.type -ne 'SequenceActionSetPauseCounter'){ $script:hits.Add("$path|$pin"); return }
  switch($n.type){
    'SequenceActionSetBoolVariableDirect' { $g.vars[$n.pins.varSet_[0].Node]=($pin -eq 'true_'); Send-Pin $g $path out_ }
    'SequenceActionControlIf' { $p=$n.pins.condition_[0]; if(Get-Value $g $p.Node $p.Pin){Send-Pin $g $path true_}else{Send-Pin $g $path false_} }
    'SequenceActionSetPauseCounter' { if($n.values.flag_ -eq 'True'){$script:raises++; Add-Count 1}else{$script:lowers++; if(!$n.new){$script:own++}; Add-Count -1}; Send-Pin $g $path out_ }
    'SequenceActionSetVariableWithProperty' { $p=$n.pins.varGet_[0]; $q=$n.pins.varSet_[0].Node; $v=Get-Value $g $p.Node $p.Pin; if($g.nodes[$q].type -eq 'SequenceVariableFloat'){$g.vars[$q]=$v}else{ if($g.nodes[$q].values.value_ -in '0,0,0,7643917','0,0,0,7743629'){throw 'The script writes a vector that only the DLL may write'}; $script:writes.Add([pscustomobject]@{T=[Math]::Round($script:now,3);V=$v;P=Get-Paused})}; Send-Pin $g $path out_ }
    'SequenceActionWaitTime' { $script:queue=@($script:queue|Where-Object{$_.P -ne $path -or $_.G -ne $g}) # a wait node keeps one time, so starting it again sets that anew
      $script:queue+=[pscustomobject]@{T=$script:now+[double]$n.values.time_;G=$g;P=$path;Id=[guid]::NewGuid()} }
    'SequenceActionInteractionStatus' { if($n.values.category_ -ne 'CATEGORY_CAMERA'){throw 'Category'}; $script:slots.CATEGORY_CAMERA=$n.values.value_ -eq 'True'; Send-Pin $g $path out_ }
    'SequenceActionSetUserControlStatus' { if($n.values.category_ -ne 'CATEGORY_BASE'){throw 'Category'}; $script:slots.CATEGORY_BASE=$n.values.value_ -eq 'True'; Send-Pin $g $path out_ }
    default { throw "Unmodelled node $($n.type)" }
  }
}
function Step-Time($to){
  while($next=$script:queue|Where-Object{$_.T -le $to+1e-9}|Sort-Object T|Select-Object -First 1){ $script:queue=@($script:queue|Where-Object Id -ne $next.Id); $script:now=$next.T; $script:shown=Get-Paused; Send-Pin $next.G $next.P out_ }
  $script:now=$to; $script:shown=Get-Paused
}
function Assert-That($ok,$text){ $script:checks++; if(!$ok){throw $text} }
$checks=0; $clamp=$true; $late=$false; $session=0

if('Counter' -in $Only){
  $m='entities_.ctrl.nodes_.[112].nodes_.'; $c='entities_.ctrl.nodes_.[0]'
  $menus=@(
    @{g='main';up=@("$m[103]|triInPorts_.triIn1"),@("$m[87]|triOutPorts_.OnReOpening");down=@("$m[73].nodes_.[0]|out_"),@("$m[98].nodes_.[0]|out_")}
    @{g='mainmap';up=,@("$c|triInPorts_.OpenMenu");down=,@("$c.nodes_.[63]|triOutPorts_.triOut1")}
    @{g='mainquest';up=,@("$c.nodes_.[42]|out_");down=,@("$c.nodes_.[70]|out_")}
    @{g='mapphoto';up=,@("$c.nodes_.[49]|false_");down=,@("$c.nodes_.[51]|false_")})
  $keep=@{'main|1'="$m[98]|triOutPorts_.triOut1";'mainmap|0'="$c.nodes_.[83]|in_"}
  foreach($menu in $menus){
    $g=Open-Graph $menu.g
    foreach($up in $menu.up){ for($k=0;$k -lt $menu.down.Count;$k++){ foreach($bits in 0..15){
      Reset-World
      foreach($round in 0,1){
        $session=($bits -shr (2*$round)) -band 1; $a=$up[0].Split('|'); Send-Pin $g $a[0] $a[1]
        Assert-That ((Get-Paused) -eq ($session -eq 0)) "$($menu.g): wrong pause while open"
        if($menu.g -in 'mainquest','mapphoto'){ Assert-That ((Test-Free) -eq ($session -eq 0)) "$($menu.g): wrong lock while open" }
        $session=($bits -shr (2*$round+1)) -band 1; $hits.Clear(); $a=$menu.down[$k][0].Split('|'); Send-Pin $g $a[0] $a[1]
        Assert-That ($count -eq 0) "$($menu.g): counter $count after closing"
        Assert-That (Test-Free) "$($menu.g): player still locked"
        $want=$keep["$($menu.g)|$k"]; if($want){ Assert-That (@($hits|Where-Object{$_ -eq $want}).Count -eq 1) "$($menu.g): flow lost or doubled" }
      }
      $a=$menu.down[$k][0].Split('|'); Send-Pin $g $a[0] $a[1]; Assert-That ($count -eq 0) "$($menu.g): second close changed the counter"
    }}}
  }
  # Another menu opened on top of the main menu, with the session changing at every step.
  $main=Open-Graph main
  foreach($menu in $menus[1..3]){ $g=Open-Graph $menu.g; foreach($bits in 0..15){
    Reset-World; $step=0
    foreach($do in @($main,$menus[0].up[0][0]),@($g,$menu.up[0][0]),@($g,$menu.down[0][0]),@($main,$menus[0].down[0][0])){ $session=($bits -shr $step) -band 1; $step++; $a=$do[1].Split('|'); Send-Pin $do[0] $a[0] $a[1]; Assert-That ($count -ge 0) 'negative counter' }
    Assert-That ($count -eq 0) "main + $($menu.g): counter $count"
  }}
  "PASS counter in main, map, quest and photo menus: $checks checks"
}

if('Esc' -in $Only){
  $g=Open-Graph pausemenu2; $P='entities_.ctrl.nodes_.[6]'; $runs=0; $left=@{}
  $exits=@("$P.nodes_.[135]|triOutPorts_.CallClose","$P.nodes_.[135]|triOutPorts_.CallBackToGame","$P|triInPorts_.CloseMenu","$P|triInPorts_.QuitMenu","$P.nodes_.[135]|triOutPorts_.ExecuteLoadRestart","$P.nodes_.[158].nodes_.[0]|selectedYesOPin_","$P.nodes_.[158]|triOutPorts_.triOut1","$P.nodes_.[172].nodes_.[5]|out_","$P.nodes_.[172].nodes_.[0]|triOutPorts_.triOut2","$P.nodes_.[172].nodes_.[0]|triOutPorts_.triOut1","$P.nodes_.[179].nodes_.[0]|selectedYesOPin_")
  foreach($late in $false,$true){ foreach($clamp in ,$true){ foreach($case in 'counter','held','other'){ foreach($bits in 0..3){ foreach($rounds in 1,2){ foreach($at in 0.1,0.35,2){ foreach($exit in $exits){
    Reset-World; $held=[int]($case -eq 'held'); $count=$held; $runs++
    foreach($round in 1..$rounds){
      $closed=$false; $start=$now; $session=$bits -band 1
      if($case -eq 'other'){$other=$true}else{Add-Count 1}
      Send-Pin $g $P triInPorts_.OpenMenu
      $stay=if($round -eq 1){$at}else{2}; Step-Time ($start+$stay/2); $session=($bits -shr 1) -band 1; Step-Time ($start+$stay)
      if($case -eq 'counter' -and $stay -eq 2){ Assert-That ((Get-Paused) -eq (($bits -band 1) -eq 0)) 'Esc: wrong pause while open' }
      if(!($bits -band 1)){ Assert-That ($lowers -eq 0 -and (Test-Free)) 'Esc: acted outside a session' }
      if($case -eq 'counter' -and $stay -eq 2){ Assert-That ((Test-Free) -eq (($bits -band 1) -eq 0)) 'Esc: wrong lock while open' }
      if(Get-Paused){ Assert-That (Test-Free) 'Esc: locked while paused' }
      $hits.Clear(); $a=$exit.Split('|'); Send-Pin $g $a[0] $a[1]
      if($exit -match 'Call|triOut1$|triOut2$|\[5\]\|' -and $exit -notmatch '\[172\].*triOut1$'){ $n=@($hits|Where-Object{$_ -match 'closeMenu_$'}).Count; $need=if($exit -match '\[5\]\|'){2}else{1}; Assert-That ($n -eq $need) "Esc: close request sent $n times from $exit" }
      Assert-That (Test-Free) 'Esc: still locked at the exit'
      if($case -eq 'other'){$other=$false}elseif(!$closed){Add-Count -1}; $closed=$true; $now+=0.05
    }
    Step-Time ($now+2); Assert-That (Test-Free) 'Esc: locked for good'
    if($case -ne 'held'){ Assert-That (!(Get-Paused)) 'Esc: stuck paused' }
    if($case -eq 'counter' -or !($bits -band 1)){ Assert-That ($count -eq $held -and $raises -eq $lowers) "Esc: counter off by $($count-$held)" }
    $left["$case, session at opening=$($bits -band 1)"]+=@($count-$held)
  }}}}}}}
  "PASS Esc menu: $runs runs"; foreach($k in $left.Keys|Sort-Object){ "  ${k}: counter left over $(($left[$k]|Sort-Object -Unique) -join ', ')" }
}

if('Signal' -in $Only){
  $m='entities_.ctrl.nodes_.[112]'; $e='entities_.ctrl.nodes_.[6]'
  $sets=@(
    @{g='main';tag=7643517;open="$m.nodes_.[87]|triOutPorts_.OnAutoSaveWaiting";list="$m.nodes_.[87]|triOutPorts_.OnOpening";again="$m.nodes_.[87]|triOutPorts_.OnReOpening";sub=@('OnSubMenuOpening','OnSubMenuOpeningWithSE','OnTutorialOpening','OnOpenMod','TriangleTop'|ForEach-Object{"$m.nodes_.[87]|triOutPorts_.$_"});back=@("$m|triInPorts_.ResumeMenu","$m.nodes_.[87]|triOutPorts_.DownTop");stop=@("$m.nodes_.[87]|triOutPorts_.OnClosing","$m.nodes_.[87]|triOutPorts_.OnQuited")}
    @{g='pausemenu2';tag=7643617;open="$e.nodes_.[135]|triOutPorts_.OnAutoSaveWaiting";list="$e.nodes_.[135]|triOutPorts_.OpenCategory";again="$e.nodes_.[135]|triOutPorts_.OpenCategory";sub=@('OpenSaveSlot','OpenLoadSlot','OpenOption','StartTutorial','OpenTitleBack','OpenExitGame','NVIDIAHighlights'|ForEach-Object{"$e.nodes_.[135]|triOutPorts_.$_"});back=@("$e.nodes_.[135]|triOutPorts_.EnterCategory","$e.nodes_.[135]|triOutPorts_.OpenCategory","$e.nodes_.[180]|finished_");stop=@("$e.nodes_.[135]|triOutPorts_.StartClose","$e.nodes_.[135]|triOutPorts_.OnQuited")})
  $session=0; $before=$checks; $turn=0
  function Assert-Report { for($i=0;$i -lt $writes.Count;$i++){ Assert-That ($writes[$i].V[1] -eq [int]$writes[$i].P) 'Wrong pause flag'; $step=if($i){$writes[$i].V[2]-$writes[$i-1].V[2]}else{$writes[0].V[2]}; Assert-That ($step -eq 1 -or ($step -eq 0 -and $writes[$i].V[0] -eq 0 -and $i -in $stops)) 'Wrong beat count' } }
  foreach($set in $sets){ $g=Open-Graph $set.g; $base=@($g.nodes.Values|Where-Object{$_.new -and $_.values.value_ -eq "0,0,0,$($set.tag)" -and $_.type -eq 'SequenceVariableVector'}).Count; Assert-That ($base -eq 1) 'Start value missing'
    foreach($sub in $set.sub){ foreach($back in $set.back){ foreach($stop in $set.stop){ foreach($gap in 0,0.03,0.1,0.25){ foreach($again in $set.open,$set.again){
      Reset-World; $fire={param($q) $a=$q.Split('|'); Send-Pin $g $a[0] $a[1]}
      # expected x per time span: open at 0, list 0.32, submenu 0.75, back 1.13, closed 1.58, open again after the gap, closed 0.5 later
      $turn++; $other=($turn%3) -eq 1; & $fire $set.open; Step-Time 0.32; & $fire $set.list; Step-Time 0.75; & $fire $sub; if($turn%3){$other=!$other}; Step-Time 1.13; & $fire $back; Step-Time 1.58; & $fire $stop
      Assert-That ($writes[-1].V[0] -eq 0) 'No closing write'; $t2=1.58+$gap; $n0=$writes.Count; $stops=@(($n0-1)); Step-Time $t2
      Assert-That ($writes.Count -eq $n0) 'Write after closing'
      & $fire $again; Step-Time ($t2+0.5); & $fire $stop; $n1=$writes.Count; $stops+=$n1-1; Assert-Report; Step-Time ($t2+1.5)
      Assert-That ($writes.Count -eq $n1 -and $queue.Count -eq 0) 'Loop still running after the last close'
      $ticks=@($writes|Where-Object{$_ -ne $writes[$n0-1] -and $_ -ne $writes[-1]})
      for($i=1;$i -lt $ticks.Count;$i++){
        $dt=$ticks[$i].T-$ticks[$i-1].T; Assert-That ($dt -gt 0.099) "Two loops at $($ticks[$i].T)"
        if($ticks[$i].T -lt 1.58 -or $ticks[$i-1].T -ge $t2){ Assert-That ($dt -lt 0.101 -and $ticks[$i].V[3] -ne $ticks[$i-1].V[3]) 'Gap in the loop' }
      }
      foreach($w in $ticks){ $x1=if($w.T -lt 0.32){0}elseif($w.T -lt 0.75){1}elseif($w.T -lt 1.13){0}elseif($w.T -lt 1.58){1}else{[int]($again -ne $set.open)}; Assert-That ($w.V[0] -eq $x1 -and $w.V[3] -in $set.tag,($set.tag+1)) "Wrong value at $($w.T)" }
    }}}}}
  }
  $g=Open-Graph mainmap; $c='entities_.ctrl.nodes_.[0]'
  foreach($gap in 0,0.03,0.1,0.25){ foreach($held in $false,$true){ foreach($session in 0,1){ foreach($stay in 0.05,0.32,1){
    Reset-World; $other=$held; $stops=@(); $at=0.0
    foreach($round in 0,1){
      Send-Pin $g $c triInPorts_.OpenMenu; Step-Time ($at+$stay/2); if($round){$other=!$other}; Step-Time ($at+$stay)
      Assert-That ($writes[-1].V[0] -eq 1 -and $writes[-1].V[3] -in 7643717,7643718) 'Map: wrong open value'
      Send-Pin $g "$c.nodes_.[63]" triOutPorts_.triOut1; $stops+=$writes.Count-1; Assert-That ($writes[-1].V[0] -eq 0 -and $writes[-1].V[3] -eq 7643717) 'Map: no closing write'
      $at+=$stay+$gap; Step-Time $at
    }
    $n1=$writes.Count; Step-Time ($at+1); Assert-That ($writes.Count -eq $n1 -and $queue.Count -eq 0) 'Map: loop still running'; Assert-Report
    $ticks=@(for($i=0;$i -lt $writes.Count;$i++){if($i -notin $stops){$writes[$i]}}); for($i=1;$i -lt $ticks.Count;$i++){ Assert-That ($ticks[$i].T-$ticks[$i-1].T -gt 0.099) 'Map: two loops' }
  }}}}
  # The dialog window: at once on opening, then every 0.1 s, one write at closing and nothing after it, also when it opens again soon.
  $g=Open-Graph systemwindow; $c='entities_.Ctrl.nodes_.[0]'
  foreach($port in 'OpenMenu','CancelFailure'){ foreach($gap in 0,0.03,0.07,0.1,0.25){ foreach($held in $false,$true){ foreach($stay in 0.05,0.1,0.32,1){
    Reset-World; $other=$held; $at=0.0
    foreach($round in 0..2){
      $n0=$writes.Count; Send-Pin $g $c "triInPorts_.$port"; Assert-That ($writes.Count -eq $n0+1) 'Dialog: no write on opening'; Step-Time ($at+$stay/2); $other=!$other; Step-Time ($at+$stay); $n1=$writes.Count
      for($i=$n0;$i -lt $n1;$i++){ $w=$writes[$i]; Assert-That ($w.V[0] -eq 1 -and $w.V[1] -eq [int]$w.P -and $w.V[3] -eq 7644017+($i-$n0)%2) 'Dialog: wrong value'; Assert-That ([Math]::Abs($w.T-$at-0.1*($i-$n0)) -lt 0.001) 'Dialog: wrong time' }
      Send-Pin $g $c triInPorts_.CloseMenu; Assert-That ($writes.Count -eq $n1+1 -and $writes[-1].V[0] -eq 0) 'Dialog: wrong closing write'
      $at+=$stay+$gap; Step-Time $at; Assert-That ($writes.Count -eq $n1+1) 'Dialog: write while closed'
    }
    Step-Time ($at+1); Assert-That ($writes.Count -eq $n1+1 -and $queue.Count -eq 0 -and $lowers -eq 0) 'Dialog: loop still running'
  }}}}
  "PASS signal in main, Esc, map and dialog menus, with pause flag and beat counter: $($checks-$before) checks"
}

# The program's own enter and leave, as read from the game: enter adds 1, leave takes 1 but never below 0, and it leaves before the
# script hears CloseMenu or QuitMenu. Random visits: main menu, map or quest or photo list on top, the map's second enter, dialogs that
# hold the pause or set the pause flag, the session starting or ending at any time.
if('Program' -in $Only){
  $rnd=[Random]::new($Seed); $clamp=$true; $M='entities_.ctrl.nodes_.[112]'; $C='entities_.ctrl.nodes_.[0]'; $before=$checks; $stat=@{lowered=0;stacked=0;second=0;dialogs=0;most=0}
  $main=Open-Graph main; $map=Open-Graph mainmap; $quest=Open-Graph mainquest; $photo=Open-Graph mapphoto
  function Fire($g,$q){ $a=$q.Split('|'); Send-Pin $g $a[0] $a[1]; Test-World }
  function Wait-Some($max){ Step-Time ($script:now+[Math]::Round($rnd.NextDouble()*$max,3)); Test-World }
  # True at every moment: nothing locked when no menu is open, nothing raised or locked by us without a session.
  function Test-World { if(!$script:open){ Assert-That (Test-Free) "run $run at ${now}: locked with no menu open" }; if(!$script:ever){ Assert-That ((Test-Free) -and $script:lowers -eq $script:own) "run $run at ${now}: acted without a session" } }
  function Open-Menu($g,$root){ $script:open++; $first=$rnd.Next(2); if($first){Add-Count 1}
    if($g.name -eq 'main'){ Fire $g "$root|triInPorts_.OpenMenu"; if(!$session){$script:mainUp=$true}; Fire $g "$root.nodes_.[103]|triInPorts_.triIn1"; Fire $g "$root.nodes_.[87]|triOutPorts_.OnAutoSaveWaiting"; Fire $g "$root.nodes_.[87]|triOutPorts_.OnOpening" } else { Fire $g "$root|triInPorts_.OpenMenu" }
    if(!$first){ $script:now+=0.02; Add-Count 1 } }
  function Close-Menu($g,$root,$stopPin){ $way=$rnd.Next(4); $port=if($way -eq 3){'QuitMenu'}else{'CloseMenu'}
    if($g.name -eq 'main' -and $way -lt 2){ $o=$lowers; Fire $g "$root.nodes_.[73].nodes_.[0]|out_" }
    if($way -lt 2){ $o=$lowers; Fire $g "$root.nodes_.$stopPin"; Assert-Unlocked $g; Wait-Some 0.4 }
    Add-Count -1; $o=$lowers; $script:now+=0.01; Fire $g "$root|triInPorts_.$port"; Assert-Unlocked $g
    if($way -ge 2){ Fire $g "$root.nodes_.$stopPin"; if($g.name -eq 'main'){ Fire $g "$root.nodes_.[73].nodes_.[0]|out_" } }
    $script:open--; Test-World }
  # A main menu underneath may hold the lock itself, so the check at the exit is for a menu that is open alone.
  function Assert-Unlocked($g){ Assert-That ($script:under -or (Test-Free)) "run $run at ${now}: $($g.name) kept the lock on its way out" }
  # Settled: with the session on since the opening and no dialog, the world runs and the player is locked. Without one it is paused and free.
  function Test-Settled($what,$sure){ Step-Time ($now+1.2); if(!$sure){return}
    if($session){ Assert-That (!(Get-Paused)) "run $run at ${now}: $what still stops the world, counter $count"; Assert-That (!(Test-Free)) "run $run at ${now}: $what runs without the lock" }
    else{ Assert-That (Get-Paused) "run $run at ${now}: $what does not pause without a session"; Assert-That (Test-Free) "run $run at ${now}: locked without a session" } }
  foreach($run in 1..$Runs){
    Reset-World; $late=[bool]$rnd.Next(2); $open=0; $own=0; $fixed=$rnd.Next(4) -gt 0; $session=$rnd.Next(4) -gt 0 -as [int]; $session=[int][bool]$session; $ever=[bool]$session
    foreach($visit in 1..(1+$rnd.Next(2))){
      $under=$false; $onMain=$rnd.Next(4) -gt 0
      if($onMain){ Open-Menu $main $M; if($rnd.Next(3)){ Test-Settled 'main menu' $fixed }else{ Wait-Some 0.5 } }
      if(!$fixed -and $rnd.Next(2)){ $session=1-$session; $ever=$ever -or $session }
      if($rnd.Next(3) -or !$onMain){
        if($onMain){ $stat.stacked++; $under=$true; Fire $main "$M|triInPorts_.SuspendMenu" }
        $kind=$rnd.Next(4)
        if($kind -lt 2){
          Open-Menu $map $C; $quick=!$rnd.Next(3); if($quick){Wait-Some 0.6}else{ $l0=$lowers; Test-Settled 'map' $fixed; $stat.most=[Math]::Max($stat.most,$lowers-$l0) }
          if($kind){ $stat.second++; Add-Count 1; if(!$quick){Test-Settled 'map after its second enter' $fixed}else{Wait-Some 0.6}; Add-Count -1; Wait-Some 0.3 }
          if($rnd.Next(3) -eq 0){ $stat.dialogs++; if($rnd.Next(2)){$other=$true; Wait-Some 1.5; $other=$false}else{ Add-Count 1; Wait-Some 1.5; Add-Count -1 }; Wait-Some 0.4 }
          Close-Menu $map $C '[63]|triOutPorts_.triOut1'
        }else{
          # These two have no pause call of their own in the program. Only the script pauses.
          $leaf,$up,$down=if($kind -eq 2){$quest,'[42]|out_','[70]|out_'}else{$photo,'[49]|false_','[51]|false_'}
          $open++; Fire $leaf "$C|triInPorts_.OpenMenu"; Fire $leaf "$C.nodes_.$up"; Test-Settled $leaf.name $fixed; Wait-Some 0.5
          $o=$lowers; Fire $leaf "$C.nodes_.$down"; Assert-Unlocked $leaf; Fire $leaf "$C|triInPorts_.CloseMenu"; $open--; Test-World
        }
        if($onMain){ Wait-Some 0.2; Fire $main "$M|triInPorts_.ResumeMenu"; if($fixed -and $session){ Step-Time ($now+0.7) ; Assert-That (!(Get-Paused)) 'Back on the main menu: world stopped' ; if($visit -eq 1){Assert-That (!(Test-Free)) "run $run at ${now}: back on the main menu without the lock"} }else{Wait-Some 0.7} }
      }
      if($onMain){ $under=$false; Close-Menu $main $M '[87]|triOutPorts_.OnClosing' }
      Wait-Some 0.8
    }
    Step-Time ($now+2); $stat.lowered+=$lowers
    Assert-That ($queue.Count -eq 0) "run ${run}: loop still running"; Assert-That (!(Get-Paused) -and $count -eq 0) "run ${run}: stuck paused, counter $count"; Assert-That (Test-Free) "run ${run}: player locked for good"
  }
  # Never more than three lowers, even when something else holds the pause flag all the time.
  foreach($set in @($main,$M),@($map,$C)){ Reset-World; $session=1; $other=$true; Add-Count 9; Send-Pin $set[0] $set[1] triInPorts_.OpenMenu; Step-Time 6; Assert-That ($lowers -eq 3 -and (Test-Free)) "Lowered $lowers times"; Send-Pin $set[0] $set[1] triInPorts_.CloseMenu; if($set[0].name -eq 'mainmap'){ Send-Pin $set[0] "$C.nodes_.[63]" triOutPorts_.triOut1 }; Step-Time 8; Assert-That ($queue.Count -eq 0 -and $raises -eq 0) 'Loop left over' }
  # A close event that never came: the next opening frees the player.
  foreach($set in @($main,$M),@($map,$C)){ Reset-World; $session=1; Add-Count 1; Send-Pin $set[0] $set[1] triInPorts_.OpenMenu; Step-Time 1; Assert-That (!(Test-Free)) 'No lock'; $session=0; Add-Count -1; Send-Pin $set[0] $set[1] triInPorts_.OpenMenu; Assert-That (Test-Free) 'Left-over lock kept'; if($set[0].name -eq 'mainmap'){ Send-Pin $set[0] "$C.nodes_.[63]" triOutPorts_.triOut1 }; Step-Time 3; Assert-That ((Test-Free) -and $queue.Count -eq 0) 'Lock came back' }
  "PASS program pause and player lock, seed ${Seed}: $Runs visits, $($checks-$before) checks ($(($stat.Keys|Sort-Object|ForEach-Object{"$_ $($stat[$_])"}) -join ', '))"
}
