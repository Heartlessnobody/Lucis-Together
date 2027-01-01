# Builds two mods. The second one has everything from the first. Use only one of them in the game.
# LT-CoopMenus-Menus.fmod: during a co-op session the main menu, map, Esc menu, quest list and photo list keep the world running,
# and the player's controls are switched off while one is open. Also writes the test signals.
# LT-CoopMenus-Dialogs.fmod: the dialog window (message boxes and choices) also tells the DLL when it is open.
# Reads the game folder, never writes to it.
param([Parameter(Mandatory)]$GameDir,[Parameter(Mandatory)]$FlagrumDir,[Parameter(Mandatory)]$WriterPath,$OutDir="$PSScriptRoot\out",[ValidateSet('Menus','Dialogs')][string[]]$Build=@('Menus','Dialogs'))
$ErrorActionPreference='Stop'
New-Item -ItemType Directory -Force $OutDir | Out-Null; $OutDir=(Resolve-Path $OutDir).Path
New-Item -ItemType Directory -Force "$OutDir\build","$OutDir\dist" | Out-Null
Get-ChildItem $FlagrumDir -Filter '*.dll' | Where-Object Name -match '^(Flagrum\.(Abstractions|Core)|Ionic|CommunityToolkit|K4os|Zstd|MemoryPack|Serilog|SixLabors)' | ForEach-Object {[void][Reflection.Assembly]::LoadFrom($_.FullName)}
[void][Reflection.Assembly]::LoadFrom("$FlagrumDir\Flagrum.Application.dll")
$mm='Flagrum.Application.Features.ModManager'
$providers=[MemoryPack.MemoryPackFormatterProvider]
$providers::Register[Flagrum.Abstractions.ModManager.Project.IFlagrumProjectArchive]((New-Object "$mm.Project.FlagrumProjectArchive+Formatter"))
$providers::Register[Flagrum.Abstractions.ModManager.Instructions.IModBuildInstruction]((New-Object "$mm.Instructions.Abstractions.ModBuildInstructionFormatter"))
$providers::Register[Flagrum.Abstractions.ModManager.Instructions.IPackedBuildInstruction]((New-Object "$mm.Instructions.Abstractions.PackedBuildInstructionFormatter"))
Add-Type -CompilerOptions '/nowarn:1701' -ReferencedAssemblies "$FlagrumDir\Flagrum.Abstractions.dll" -TypeDefinition 'using Flagrum.Abstractions.ModManager.Instructions;
public class ReadOnlyFactory:IModBuildInstructionFactory{
public T Create<T>() where T:IModBuildInstruction {throw new System.NotSupportedException();}
public void Inject(IModBuildInstruction item){}
}'
# Preserve pointer text as well as the reference attributes when serializing.
Add-Type -TypeDefinition (Get-Content $WriterPath -Raw).Replace('namespace Flagrum.Core.Entities.Xml2;','namespace LocalGraph;').Replace('el.AttributeList[index].Value == "Fixid"','el.AttributeList[index].Value == "Fixid" || el.AttributeList[index].Value == "pointer"')

function ConvertTo-Graph([byte[]]$bytes){ [xml][Text.Encoding]::UTF8.GetString([Flagrum.Core.Entities.Xml2.XmlBinary2Document]::ToXml($bytes)) }
function ConvertFrom-Graph($graph){ ,[LocalGraph.XmlBinary2Writer]::new([Text.Encoding]::UTF8.GetBytes($graph.OuterXml)).Write() }
function Get-Node($path){ $n=$x.SelectSingleNode("/package/objects/object[@path='$path']"); if(!$n){throw "Missing node $path"}; $n }
function Get-Links($node,$pin){ ,@($node.SelectNodes($pin.Replace('.','/')+'/connections_/reference')) }
function Add-Link($from,$pin,$to,$toPin,$before,[switch]$First){
  $slot=$from.SelectSingleNode($pin.Replace('.','/'))
  if(!$slot){ $slot=$x.CreateElement($pin); $slot.InnerXml='<connections_ />'; [void]$from.PrependChild($slot) }
  $list=$slot.SelectSingleNode('connections_')
  $ref=$x.CreateElement('reference')
  $ref.SetAttribute('objectIndex',$to.GetAttribute('objectIndex')); $ref.SetAttribute('reference','True')
  $ref.SetAttribute('relativePath',$toPin); $ref.SetAttribute('object',$to.GetAttribute('path'))
  if($First){$before=$list.FirstChild}
  if($before){[void]$list.InsertBefore($ref,$before)}else{[void]$list.AppendChild($ref)}
}
function Connect-Pins($from,$pin,$to,$toPin,[switch]$First){ Add-Link $from $pin $to $toPin -First:$First; Add-Link $to $toPin $from $pin }
function New-Node($type,$properties){
  $id=$x.package.objects.ChildNodes.Count; $path=$owner.GetAttribute('path')+".nodes_.[$id]"
  $n=$x.CreateElement('object')
  $attrs=[ordered]@{objectIndex="$id";ownerPath='nodes_';checked='True';type=$type;path=$path;name="[$id]";ownerIndex=$owner.GetAttribute('objectIndex');owner=$owner.GetAttribute('path')}
  foreach($k in $attrs.Keys){$n.SetAttribute($k,$attrs[$k])}
  $n.InnerXml=$properties; [void]$x.package.objects.AppendChild($n)
  $ref=$x.CreateElement('reference'); $ref.SetAttribute('objectIndex',"$id"); $ref.SetAttribute('reference','True'); $ref.SetAttribute('object',$path)
  [void]$owner.SelectSingleNode('nodes_').AppendChild($ref); $n
}

$iso='<Isolated_ type="bool">False</Isolated_>'; $fw='SQEX.Ebony.Framework.Sequence'; $sys='Black.Sequence.Action.System'
function New-Flag { New-Node "$fw.Variable.SequenceVariableBool" '<value_ type="bool">False</value_>' }
function New-Vector($value){ New-Node "$fw.Variable.SequenceVariableVector" "<value_ type=`"float4`">$value</value_>" }
function New-Set($var){ $n=New-Node "$fw.Action.SequenceActionSetBoolVariableDirect" $iso; Connect-Pins $n varSet_ $var set_; $n }
function New-If($data,$pin){ $n=New-Node 'Black.Sequence.Control.SequenceActionControlIf' $iso; Connect-Pins $data $pin $n condition_; $n }
function New-IfPaused { New-If (New-Node "$sys.SequenceActionGetPause" $iso) isPaused_pin_ }
function New-Counter($raise){ New-Node "$sys.SequenceActionSetPauseCounter" "$iso<flag_ type=`"bool`">$raise</flag_>" }
function New-Wait($s){ New-Node "$fw.Action.SequenceActionWaitTime" "<delayType_ value=`"1`" type=`"enum`">DT_TIME</delayType_><time_ type=`"float`">$s</time_><isRandom_ type=`"bool`">False</isRandom_><randomMin_ type=`"float`">1</randomMin_><randomMax_ type=`"float`">2</randomMax_><forceAtPause_ type=`"bool`">True</forceAtPause_><forceFrameCount_ type=`"bool`">False</forceFrameCount_>" }
# The game's own switches for player controls and for talk, shop and pick-up prompts, as its online menu uses them. Each owner has a slot
# of its own and the player is free when all slots are on. No game script or program call found uses these two slots of these switches.
function New-Status($on){
  $talk=New-Node 'Black.Sequence.Actor.SequenceActionInteractionStatus' "$iso<category_ value=`"8`" type=`"enum`">CATEGORY_CAMERA</category_><value_ type=`"bool`">$on</value_>"
  $move=New-Node 'Black.Sequence.Action.Level.SequenceActionSetUserControlStatus' "$iso<category_ value=`"0`" type=`"enum`">CATEGORY_BASE</category_><value_ type=`"bool`">$on</value_>"
  Connect-Pins $talk out_ $move in_; @{in=$talk;out=$move}
}
# Remember the lock, then switch off. Does nothing if this menu already holds it. Every path goes on to the next pin.
function New-Lock($locked,$next,$nextPin){
  $if=New-If $locked get_; $set=New-Set $locked; $off=New-Status False
  Connect-Pins $if false_ $set true_; Connect-Pins $set out_ $off.in in_
  if($next){ Connect-Pins $if true_ $next $nextPin; Connect-Pins $off.out out_ $next $nextPin }
  $if
}
# Switch on again if this menu holds the lock.
function New-Unlock($locked,$next,$nextPin){
  $if=New-If $locked get_; $clear=New-Set $locked; $free=New-Status True
  Connect-Pins $if true_ $clear false_; Connect-Pins $clear out_ $free.in in_
  if($next){ Connect-Pins $if false_ $next $nextPin; Connect-Pins $free.out out_ $next $nextPin }
  $if
}
# Everything that led to one pin leads to another one instead. Connector drawings move along with it.
function Move-Input($node,$pin,$to,$toPin){
  $path=$node.GetAttribute('path'); $old=Get-Links $node $pin; if(!$old.Count){throw "No links on $path $pin"}
  $users=@($x.SelectNodes("//reference[@object='$path' and @relativePath='$pin']"))
  $slot=$x.CreateElement($toPin); $slot.InnerXml='<connections_ />'; [void]$to.PrependChild($slot)
  foreach($r in $old){[void]$slot.FirstChild.AppendChild($r)}
  foreach($r in $users){ $r.SetAttribute('object',$to.GetAttribute('path')); $r.SetAttribute('objectIndex',$to.GetAttribute('objectIndex')); $r.SetAttribute('relativePath',$toPin) }
}
# The DLL writes x = 1 here during a session. The scripts only read it.
function New-Session {
  $mode=New-Vector '0,0,0,7743629'
  $split=New-Node "$fw.Variable.Conversion.SequenceConversionVectorToFloat" ''; $half=New-Node "$fw.Variable.SequenceConstFloat" '<value_ type="float">0.5</value_>'
  $cmp=New-Node "$fw.Variable.SequenceOperatorCompare" '<operator_ value="4" type="enum">GREATER_THAN</operator_>'
  Connect-Pins $mode get_ $split v_; Connect-Pins $split x_ $cmp in1_; Connect-Pins $half out_ $cmp in2_; $cmp
}

# Raise only outside a session and remember it. Lower only what was raised. The flow past each node is kept.
function Edit-Counter($paths,[switch]$Lock){
  $all=@($x.SelectNodes("//object[contains(@type,'.SequenceActionSetPauseCounter')]")|ForEach-Object{$_.GetAttribute('path')})
  if(Compare-Object $all $paths){throw 'Unexpected set of pause nodes'}
  $session=New-Session; $raised=New-Flag
  if($Lock){ $locked=New-Flag; $unlock=New-Unlock $locked; foreach($pin in 'CloseMenu','QuitMenu'){Connect-Pins $owner "triInPorts_.$pin" $unlock in_ -First} }
  foreach($path in $paths){
    $n=Get-Node $path; $next=Get-Links $n out_; $up=$n.SelectSingleNode('flag_').InnerText -eq 'True'
    $known=New-If $raised get_; $set=New-Set $raised; $head=$known; $skips=@()
    if($up){
      $head=New-If $session out_; Connect-Pins $head false_ $known in_; Connect-Pins $known false_ $set true_; $skips=@(@($head,'true_'),@($known,'true_'))
    }else{ Connect-Pins $known true_ $set false_; $skips=,@($known,'false_') }
    Move-Input $n set_ $head in_
    if($Lock){
      if($up){ $free=New-Status True; Connect-Pins $head true_ (New-Lock $locked) in_; Connect-Pins $head false_ $free.in in_ }
      else{ foreach($r in @(Get-Links $head in_)){ Connect-Pins (Get-Node $r.GetAttribute('object')) $r.GetAttribute('relativePath') $unlock in_ -First } }
    }
    Connect-Pins $set out_ $n set_
    foreach($t in $next){ foreach($s in $skips){ Connect-Pins $s[0] $s[1] (Get-Node $t.GetAttribute('object')) $t.GetAttribute('relativePath') } }
  }
}

# Undo the program's pause after opening during a session, and give it back before every way out.
function Edit-PauseMenu($root){
  $session=New-Session; $armed=New-Flag; $lowered=New-Flag; $pending=New-Flag; $locked=New-Flag
  $fresh=New-Set $locked; $free=New-Status True
  # Opening: forget old state, wait, then lower once if the menu is still open and the game is paused.
  $forget=New-Set $lowered; $reset=New-Set $pending; $coop=New-If $session out_; $arm=New-Set $armed; $wait=New-Wait 0.3; $open=New-If $armed get_; $disarm=New-Set $armed
  $paused=New-IfPaused; $try=New-Set $pending; $lower=New-Counter False; $settle=New-Wait 0.1
  $here=New-If $pending get_; $done=New-Set $pending; $still=New-IfPaused; $keep=New-Set $lowered
  Connect-Pins $owner triInPorts_.OpenMenu $forget false_; Connect-Pins $forget out_ $reset false_; Connect-Pins $reset out_ $fresh false_; Connect-Pins $fresh out_ $free.in in_; Connect-Pins $free.out out_ $coop in_
  Connect-Pins $coop true_ $arm true_; Connect-Pins $arm out_ $wait in_; Connect-Pins $wait out_ $open in_
  Connect-Pins $open true_ $disarm false_; Connect-Pins $disarm out_ $paused in_; Connect-Pins $paused true_ $try true_
  Connect-Pins $try out_ $lower set_; Connect-Pins $lower out_ $settle in_; Connect-Pins $settle out_ $here in_
  Connect-Pins $here true_ $done false_; Connect-Pins $done out_ $still in_; Connect-Pins $still false_ $keep true_; Connect-Pins $keep out_ (New-Lock $locked) in_
  # Leaving: raise once if the lower is known to have worked. If the menu closes during the settle time, look at the pause first.
  function New-Leave($next,$nextPin){
    $stop=New-Set $armed; $if=New-If $lowered get_; $clear=New-Set $lowered; $raise=New-Counter True
    $early=New-If $pending get_; $drop=New-Set $pending; $check=New-IfPaused
    Connect-Pins $stop out_ (New-Unlock $locked $if in_) in_; Connect-Pins $if true_ $clear false_; Connect-Pins $clear out_ $raise set_
    Connect-Pins $if false_ $early in_; Connect-Pins $early true_ $drop false_; Connect-Pins $drop out_ $check in_; Connect-Pins $check false_ $raise set_
    if($next){ Connect-Pins $early false_ $next $nextPin; Connect-Pins $check true_ $next $nextPin; Connect-Pins $raise out_ $next $nextPin }
    $stop
  }
  # The script asks the program to close here: everything that led to closeMenu_ now passes through the leave steps first.
  foreach($suffix in '[160]','[172].nodes_.[12]','[175]'){
    $menu=Get-Node "$root.nodes_.$suffix"; $gate=New-Set $armed   # clears the "still open" flag, then runs the leave steps
    Move-Input $menu closeMenu_ $gate false_
    Connect-Pins $gate out_ (New-Leave $menu closeMenu_) false_
  }
  # Other ways out: close or quit asked by the program, load, back to title, tutorial restart, exit game.
  $leave=New-Leave
  Connect-Pins $owner triInPorts_.CloseMenu $leave false_ -First
  Connect-Pins $owner triInPorts_.QuitMenu $leave false_ -First
  Connect-Pins (Get-Node "$root.nodes_.[135]") triOutPorts_.ExecuteLoadRestart $leave false_ -First
  Connect-Pins (Get-Node "$root.nodes_.[158].nodes_.[0]") selectedYesOPin_ $leave false_ -First
  Connect-Pins (Get-Node "$root.nodes_.[172].nodes_.[0]") triOutPorts_.triOut1 $leave false_ -First
  Connect-Pins (Get-Node "$root.nodes_.[179].nodes_.[0]") selectedYesOPin_ $leave false_ -First
}

# Main menu and map: the program pauses these itself. While the menu is open in a session, look at the pause every half second and
# lower the counter if the game is paused, at most three times per opening, then lock the player once the game runs.
# Nothing is raised on the way out: the program lets go of its own pause before it tells the script that the menu closes, so a raise
# would come too late and could leave the game paused for good. Its own "leave" does nothing when the counter is already 0.
function Edit-ProgramPause($root,$exits,[switch]$Always){
  $session=New-Session; $active=New-Flag; $alive=New-Flag; $locked=New-Flag
  $used=New-Node "$fw.Variable.SequenceVariableFloat" '<value_ type="float">0</value_>'; $zero=New-Float 0; $limit=New-Float 3
  $add=New-Node "$fw.Variable.SequenceOperatorAdd" ''; Connect-Pins $used get_ $add in1_; Connect-Pins (New-Float 1) out_ $add in2_
  $room=New-Node "$fw.Variable.SequenceOperatorCompare" '<operator_ value="4" type="enum">GREATER_THAN</operator_>'; Connect-Pins $limit out_ $room in1_; Connect-Pins $used get_ $room in2_
  if(!$Always){ $tried=New-Node "$fw.Variable.SequenceOperatorCompare" '<operator_ value="4" type="enum">GREATER_THAN</operator_>'; Connect-Pins $used get_ $tried in1_; Connect-Pins $zero out_ $tried in2_ }
  # Opening: forget old state, free a lock left over from before, then start in a session. A loop that is still ending is used again.
  $still=New-Set $active; $fresh=New-Set $locked; $free=New-Status True; $clear=New-Copy $zero $used; $coop=New-If $session out_
  $go=New-Set $active; $running=New-If $alive get_; $wake=New-Set $alive; $end=New-Set $alive; $first=New-Wait 0.3
  Connect-Pins $owner triInPorts_.OpenMenu $still false_; Connect-Pins $still out_ $fresh false_; Connect-Pins $fresh out_ $free.in in_
  Connect-Pins $free.out out_ $clear in_; Connect-Pins $clear out_ $coop in_; Connect-Pins $coop true_ $go true_
  Connect-Pins $go out_ $running in_; Connect-Pins $running false_ $wake true_; Connect-Pins $wake out_ $first in_
  $ticks=foreach($n in 0,1){
    $open=New-If $active get_; $paused=New-IfPaused; $can=New-If $room out_; $note=New-Copy $add $used; $lower=New-Counter False; $settle=New-Wait 0.1
    $here=New-If $active get_; $again=New-IfPaused; $did=if(!$Always){New-If $tried out_}; $wait=New-Wait 0.5; $lock=New-Lock $locked $wait in_
    Connect-Pins $open false_ $end false_; Connect-Pins $open true_ $paused in_
    Connect-Pins $paused true_ $can in_; Connect-Pins $can false_ $wait in_; Connect-Pins $can true_ $note in_; Connect-Pins $note out_ $lower set_; Connect-Pins $lower out_ $settle in_
    Connect-Pins $settle out_ $here in_; Connect-Pins $here false_ $end false_; Connect-Pins $here true_ $again in_; Connect-Pins $again true_ $wait in_; Connect-Pins $again false_ $lock in_
    # The main menu always starts paused, so if the game runs, this menu or the one on top undid it. The map has modes without a pause.
    if($did){ Connect-Pins $paused false_ $did in_; Connect-Pins $did false_ $wait in_; Connect-Pins $did true_ $lock in_ }else{ Connect-Pins $paused false_ $lock in_ }
    @{in=$open;wait=$wait}
  }
  Connect-Pins $first out_ $ticks[0].in in_; Connect-Pins $ticks[0].wait out_ $ticks[1].in in_; Connect-Pins $ticks[1].wait out_ $ticks[0].in in_
  # The loop also runs with another menu on top. That is safe because nothing is raised: whoever lowers first is enough.
  # Every way out.
  $leave=New-Set $active; Connect-Pins $leave out_ (New-Unlock $locked) in_
  foreach($pin in 'CloseMenu','QuitMenu'){ Connect-Pins $owner "triInPorts_.$pin" $leave false_ -First }
  foreach($from in $exits){ $path,$pin=$from.Split('|'); Connect-Pins (Get-Node "$root.nodes_.$path") $pin $leave false_ -First }
  $locked
}

# Dialog window: this script only runs while a window is open, so it only signals. From OpenMenu to CloseMenu it writes (1, paused, beats,
# tag or tag + 1) every 0.1 s, the first time at once, and x = 0 at closing. The DLL decides and switches the pause off.
# Every opening starts the loop again, because a wait may not survive the closing. An older loop that comes back soon ends: each half
# keeps the number of its beat, and after its wait the loop ends if another beat came since.
function Edit-Window($tag){
  $signal=New-Vector "0,0,0,$tag"; $want=New-Flag; $numbers=@((New-Float 0),(New-Float 1)); $tags=@((New-Float $tag),(New-Float ($tag+1)))
  $beats=New-Node "$fw.Variable.SequenceVariableFloat" '<value_ type="float">0</value_>'; $add=New-Node "$fw.Variable.SequenceOperatorAdd" ''; Connect-Pins $beats get_ $add in1_; Connect-Pins $numbers[1] out_ $add in2_
  $marks=foreach($n in 0,1){ New-Node "$fw.Variable.SequenceVariableFloat" '<value_ type="float">0</value_>' }
  $halves=foreach($n in 0,1){
    $same=New-Node "$fw.Variable.SequenceOperatorCompare" '<operator_ value="0" type="enum">EQUAL_EQUAL</operator_>'; Connect-Pins $beats get_ $same in1_; Connect-Pins $marks[1-$n] get_ $same in2_
    $alone=New-If $same out_; $mark=New-Copy $add $marks[$n]; $more=New-If $want get_; $beat=New-Copy $add $beats; $wait=New-Wait 0.1
    Connect-Pins $alone true_ $more in_; Connect-Pins $more true_ $mark in_; Connect-Pins $mark out_ $beat in_
    Connect-Pins $beat out_ (New-Report $signal 1 $beats $tags[$n] $numbers $wait in_) in_; @{in=$alone;begin=$mark;wait=$wait}
  }
  foreach($n in 0,1){ Connect-Pins $halves[$n].wait out_ $halves[1-$n].in in_ }
  $open=New-Set $want; Connect-Pins $open out_ $halves[0].begin in_
  foreach($pin in 'OpenMenu','CancelFailure'){ Connect-Pins $owner "triInPorts_.$pin" $open true_ }
  $stop=New-Set $want; Connect-Pins $stop out_ (New-Report $signal 0 $beats $tags[0] $numbers) in_; Connect-Pins $owner triInPorts_.CloseMenu $stop false_ -First
}
function New-Float($value){ New-Node "$fw.Variable.SequenceConstFloat" "<value_ type=`"float`">$value</value_>" }
# Copies a computed value into a variable.
function New-Copy($from,$target,[switch]$Vector){
  $t=if($Vector){'<type_ value="3" type="enum">SVT_VECTOR</type_><typeLast_ value="3" type="enum">SVT_VECTOR</typeLast_>'}else{'<type_ value="2" type="enum">SVT_FLOAT</type_><typeLast_ value="2" type="enum">SVT_FLOAT</typeLast_>'}
  $n=New-Node "$fw.Action.SequenceActionSetVariableWithProperty" ($iso+'<varRandomMin_><isBrowsable_ type="bool">False</isBrowsable_></varRandomMin_><varRandomMax_><isBrowsable_ type="bool">False</isBrowsable_></varRandomMax_>'+$t+'<boolValue_ type="bool">False</boolValue_><intValue_ type="int">0</intValue_><floatValue_ type="float">0</floatValue_><vectorValue_ type="float4">0,0,0,0</vectorValue_><isRandom_ type="bool">False</isRandom_><randomMin_ type="float">0</randomMin_><randomMax_ type="float">100</randomMax_>')
  Connect-Pins $from out_ $n varGet_; Connect-Pins $n varSet_ $target set_
  foreach($pin in 'varGet_','varSet_'){ $label=$x.CreateElement('pinName_'); $label.SetAttribute('type','string'); $label.InnerText='Value'; [void]$n.SelectSingleNode($pin).PrependChild($label) }
  $n
}
# Writes (x, 1 if the game says paused else 0, beats, w), then runs the next pin. x is 0 or 1.
function New-Report($signal,$xValue,$beats,$wValue,$numbers,$next,$nextPin){
  $if=New-IfPaused
  foreach($y in 1,0){
    $v=New-Node "$fw.Variable.Conversion.SequenceConversionFloatToVector" ''
    Connect-Pins $numbers[$xValue] out_ $v x_; Connect-Pins $numbers[$y] out_ $v y_; Connect-Pins $beats get_ $v z_; Connect-Pins $wValue out_ $v w_
    $write=New-Copy $v $signal -Vector; Connect-Pins $if $(if($y){'true_'}else{'false_'}) $write in_
    if($next){Connect-Pins $write out_ $next $nextPin}
  }
  $if
}
# While the menu is open, write (list on top, paused, beats, tag or tag + 1) about every 0.1 s. One loop at most: a stopped loop
# ends at its next tick, and a menu that reopens before that tick keeps using it.
# A menu that closes on top of this one frees the player too, so each beat locks again while this menu holds the lock.
function Edit-Signal($root,$tag,$map,$locked){
  $signal=New-Vector "0,0,0,$tag"; $want=New-Flag; $alive=New-Flag; $top=New-Flag
  $beats=New-Node "$fw.Variable.SequenceVariableFloat" '<value_ type="float">0</value_>'; $numbers=@((New-Float 0),(New-Float 1)); $tags=@((New-Float $tag),(New-Float ($tag+1)))
  $add=New-Node "$fw.Variable.SequenceOperatorAdd" ''; Connect-Pins $beats get_ $add in1_; Connect-Pins $numbers[1] out_ $add in2_
  $start=New-Set $want; $running=New-If $alive get_; $wake=New-Set $alive; $end=New-Set $alive
  Connect-Pins $start out_ $running in_; Connect-Pins $running false_ $wake true_
  $ticks=foreach($n in 0,1){
    $beat=New-Copy $add $beats; $which=New-If $top get_; $wait=New-Wait 0.1; $more=New-If $want get_
    Connect-Pins $beat out_ $which in_
    foreach($k in 1,0){ Connect-Pins $which $(if($k){'true_'}else{'false_'}) (New-Report $signal $k $beats $tags[$n] $numbers $wait in_) in_ }
    Connect-Pins $wait out_ $more in_; Connect-Pins $more false_ $end false_; @{in=$beat;more=$more}
  }
  Connect-Pins $wake out_ $ticks[0].in in_; foreach($n in 0,1){
    $next=$ticks[1-$n].in
    if($locked){ $held=New-If $locked get_; $off=New-Status False; Connect-Pins $ticks[$n].more true_ $held in_; Connect-Pins $held true_ $off.in in_; Connect-Pins $off.out out_ $next in_; Connect-Pins $held false_ $next in_ }
    else{ Connect-Pins $ticks[$n].more true_ $next in_ }
  }
  $stop=New-Set $want; Connect-Pins $stop out_ (New-Report $signal 0 $beats $tags[0] $numbers) in_
  $openHidden=New-Set $top; $openList=New-Set $top; $show=New-Set $top; $hide=New-Set $top
  Connect-Pins $openHidden out_ $start true_; Connect-Pins $openList out_ $start true_
  $to=@{Open=@($openHidden,'false_');OpenList=@($openList,'true_');Show=@($show,'true_');Hide=@($hide,'false_');Stop=@($stop,'false_')}
  foreach($kind in $map.Keys){ foreach($from in $map[$kind]){ $path,$pin=$from.Split('|'); Connect-Pins $(if($path){Get-Node "$root.nodes_.$path"}else{Get-Node $root}) $pin $to[$kind][0] $to[$kind][1] } }
}
# Every link as "from | pin | to | pin | connector", plus the nodes with their links taken out.
function Get-Shape($graph){
  $links=[Collections.Generic.List[string]]::new(); $bodies=[ordered]@{}; $lone=[Collections.Generic.List[string]]::new(); $have=[Collections.Generic.HashSet[string]]::new(); $index=0
  foreach($o in $graph.package.objects.ChildNodes){
    $path=$o.GetAttribute('path'); if($o.GetAttribute('objectIndex') -ne "$index"){throw "Bad index $path"}; $index++
    foreach($r in $o.SelectNodes('.//connections_/reference')){
      $pin=$r.ParentNode.ParentNode.LocalName; $up=$r.ParentNode.ParentNode.ParentNode; if($up -ne $o){$pin=$up.LocalName+'.'+$pin}
      $links.Add("$path | $pin | $($r.GetAttribute('object')) | $($r.GetAttribute('relativePath'))$(if($r.HasAttribute('connectorObject')){' | via '+$r.GetAttribute('connectorObject')})")
      [void]$have.Add("$path|$pin|$($r.GetAttribute('object'))|$($r.GetAttribute('relativePath'))")
      if($r.HasAttribute('connectorObject')){[void]$have.Add("$path|$pin|$($r.GetAttribute('connectorObject'))|$($r.GetAttribute('connectorRelativePath'))")}
      # The game's own scripts hold a few dead links with index -1.
      $at=[int]$r.GetAttribute('objectIndex'); $peer=if($at -ge 0){$graph.package.objects.ChildNodes[$at]}
      if(!$peer -or $peer.GetAttribute('path') -ne $r.GetAttribute('object')){$lone.Add("wrong index: $($links[-1])")}
    }
    $copy=$o.CloneNode($true); foreach($r in @($copy.SelectNodes('.//connections_/reference|nodes_/reference'))){[void]$r.ParentNode.RemoveChild($r)}
    if($bodies.Contains($path)){throw "Duplicate path $path"}
    $bodies[$path]=$copy.OuterXml -replace '<(\w+)></\1>','<$1 />'
  }
  # A link drawn through a connector is stored on both pins and on the connector, so all three are checked.
  foreach($h in $have){ $p=$h.Split('|'); if(!$have.Contains("$($p[2])|$($p[3])|$($p[0])|$($p[1])")){$lone.Add($h)} }
  @{links=$links;bodies=$bodies;lone=$lone;nodes=@($graph.SelectNodes('//nodes_/reference')|ForEach-Object{$_.GetAttribute('object')})}
}

$m='entities_.ctrl.nodes_.[112]'; $c='entities_.ctrl.nodes_.[0]'; $e='entities_.ctrl.nodes_.[6]'; $w='entities_.Ctrl.nodes_.[0]'
$mainMap=[ordered]@{ Open=@('[87]|triOutPorts_.OnAutoSaveWaiting'); OpenList='[87]|triOutPorts_.OnOpening','[87]|triOutPorts_.OnReOpening'; Show='|triInPorts_.ResumeMenu','[87]|triOutPorts_.UpTop','[87]|triOutPorts_.DownTop','[87]|triOutPorts_.LeftTop','[87]|triOutPorts_.RightTop'
  Hide='[87]|triOutPorts_.OnSubMenuOpening','[87]|triOutPorts_.OnSubMenuOpeningWithSE','[87]|triOutPorts_.OnTutorialOpening','[87]|triOutPorts_.OnOpenMod','[87]|triOutPorts_.TriangleTop','|triInPorts_.SuspendMenu'; Stop='[87]|triOutPorts_.OnClosing','[87]|triOutPorts_.OnQuited' }
$escMap=[ordered]@{ Open=@('[135]|triOutPorts_.OnAutoSaveWaiting'); OpenList=@('[135]|triOutPorts_.OpenCategory'); Show='[135]|triOutPorts_.EnterCategory','[135]|triOutPorts_.MoveCategory','[180]|finished_'
  Hide='[135]|triOutPorts_.OpenSaveSlot','[135]|triOutPorts_.OpenLoadSlot','[135]|triOutPorts_.OpenOption','[135]|triOutPorts_.StartTutorial','[135]|triOutPorts_.OpenTitleBack','[135]|triOutPorts_.OpenExitGame','[135]|triOutPorts_.NVIDIAHighlights'; Stop='[135]|triOutPorts_.StartClose','[135]|triOutPorts_.OnQuited' }
$mapMap=[ordered]@{ Open=@(); OpenList=@('|triInPorts_.OpenMenu'); Show=@(); Hide=@(); Stop=@('[63]|triOutPorts_.triOut1') }
$mods=@(
  @{File='LT-CoopMenus-Menus';Guid='18415389-d4f4-473d-851d-59e8e87d341e';Name='Lucis Together - Co-op menus (menus)';About='During a co-op session the main menu, map and Esc menu keep the world running and lock the player while open. Includes the test signals.';Items=@(
    @{Name='menu/main/script/menuswfentry_main';Hash='ECE227F5765903F2558427E34C3C67DB55D6E23617289A5B88885D95968B37B5';Root=$m;Pause="$m.nodes_.[103].nodes_.[11]","$m.nodes_.[108]","$m.nodes_.[73].nodes_.[1]","$m.nodes_.[98].nodes_.[1]";Tag=7643517;Map=$mainMap;Exits='[87]|triOutPorts_.OnClosing','[87]|triOutPorts_.OnQuited'}
    @{Name='menu/main_map/script/menuswfentry_mainmap';Hash='2E307BFC0A059BD3D5C9EBC61BCAF0F68AEBE901FC3A0515789A966E591C9784';Root=$c;Pause="$c.nodes_.[98]","$c.nodes_.[99]";Tag=7643717;Map=$mapMap;Exits=@('[63]|triOutPorts_.triOut1')}
    @{Name='menu/main_quest/script/menuswfentry_mainquest';Hash='92324C072ADE0EA6401F2EEB6C759F98B86F3C3F1994401BB755EF8EDC046DC4';Root=$c;Pause="$c.nodes_.[71]","$c.nodes_.[72]"}
    @{Name='menu/inn/script/menuswfentry_mapphoto';Hash='DA626D2B7F7D232C653B9748D084105B98D441D7089278F53A1673D612B06FFE';Root=$c;Pause="$c.nodes_.[52]","$c.nodes_.[53]"}
    @{Name='menu/pause/script/menuswfentry_pausemenu2';Hash='6A6B6DD869A5A4D59D9FAC1128F409A2396B7ECE588609C9748C35EDC116D292';Root=$e;Tag=7643617;Map=$escMap})})
$mods+=@{File='LT-CoopMenus-Dialogs';Guid='015845c1-666a-478e-8fa9-1ce4a48396d5';Name='Lucis Together - Co-op menus (menus, dialogs)';About='The main menu, map and Esc menu, and with the co-op mod and its DLL message and choice windows and tips too, keep the world running during a co-op session. Includes the test signals.';Items=$mods[0].Items+@(
    @{Name='menu/system_window/script/menuswfentry_systemwindow';Hash='9FDCA7A7884D8420E29DB4EABA0E9A2105B265DBC72FE80BB5FE26B537FA1B74';Root=$w;Window=7644017})}
$mods=@($mods|Where-Object{$_.File.Split('-')[-1] -in $Build})

foreach($mod in $mods){
  $archives=@(); $payload=@{}
  foreach($item in $mod.Items){
    $rel=$item.Name.Replace('/','\')+'.earc'; $src="$GameDir\datas\$rel"; $uri="data://$($item.Name).ebex"; $leaf=Split-Path $item.Name -Leaf; $dst="$OutDir\build\$leaf.earc"
    if((Get-FileHash $src).Hash -ne $item.Hash){throw "Unexpected game archive $rel"}
    $a=[Flagrum.Core.Archive.EbonyArchive]::new($src)
    try{
      $file=$a[$uri]; $original=$file.GetReadableData(); $flags=$file.Flags; $x=ConvertTo-Graph $original; $before=Get-Shape $x
      if((ConvertTo-Graph (ConvertFrom-Graph $x)).OuterXml -cne $x.OuterXml){throw "The writer alters the untouched script $uri"}
      $owner=Get-Node $item.Root
      if($item.Window){Edit-Window $item.Window}elseif($item.Pause){Edit-Counter $item.Pause -Lock:(!$item.Exits)}else{Edit-PauseMenu $item.Root}
      $held=if($item.Exits){Edit-ProgramPause $item.Root $item.Exits -Always:($item.Root -eq $m)}
      if($item.Tag){Edit-Signal $item.Root $item.Tag $item.Map $held}
      foreach($e in $x.SelectNodes("//connections_[not(node())]")){$e.IsEmpty=$true}
      $bytes=[byte[]](ConvertFrom-Graph $x)
      $processed=$null; $f=New-Object "$mm.Mod.FmodFragment"
      $f.Data=[Flagrum.Core.Archive.EbonyArchiveFile]::GetProcessedData($uri,$flags,$bytes,0,$true,[ref]$processed)
      $f.OriginalSize=$bytes.Length; $f.ProcessedSize=$f.Data.Length; $f.Flags=$processed.Flags; $f.Key=$processed.Key; $f.RelativePath=$processed.RelativePath
      $f.Write("$OutDir\build\$leaf.ffg")
      $i=New-Object "$mm.Instructions.ReplacePackedFileBuildInstruction"
      $i.Uri=$uri; $i.Flags=$flags; $i.FilePath="$leaf.ffg"; $i.DataSource="$OutDir\build\$leaf.ffg"
      $p=New-Object "$mm.Project.FlagrumProjectArchive"; $p.RelativePath=$rel; $p.Type='Change'; $p.Flags=$a.Header.Flags; $p.Instructions.Add($i); $archives+=$p
      $a.UpdateFile($uri,$bytes); $a.WriteToFile($dst,[Flagrum.Abstractions.LuminousGame]::FFXV)
    }finally{$a.Dispose()}
    $payload[$rel]=@{uri=$uri;bytes=$bytes;xml=$x;before=$before;src=$src;dst=$dst;leaf=$leaf}
  }
  $meta=New-Object "$mm.Mod.FlagrumModMetadata"
  $meta.Guid=$mod.Guid; $meta.Name=$mod.Name; $meta.Author='Lucis Together'; $meta.Description=$mod.About
  $meta.Readme='Test only. Use a spare save, do not save while it is on, and disable it before regular play.'; $meta.Archives=$archives; $meta.Instructions=@()
  $fm=New-Object "$mm.Mod.FlagrumMod"; $fm.Metadata=$meta; $fm.ThumbnailPath="$OutDir\build\$($mod.File).png"
  $img=[Drawing.Bitmap]::new(600,340); $canvas=[Drawing.Graphics]::FromImage($img); $canvas.Clear([Drawing.Color]::FromArgb(14,25,43)); $canvas.TextRenderingHint='AntiAliasGridFit'
  $canvas.DrawString('LUCIS TOGETHER',[Drawing.Font]::new('Georgia',34),[Drawing.Brushes]::White,38,95); $canvas.DrawString($mod.Name.Substring(17),[Drawing.Font]::new('Segoe UI',17),[Drawing.Brushes]::Turquoise,42,190)
  $img.Save($fm.ThumbnailPath,[Drawing.Imaging.ImageFormat]::Png); $canvas.Dispose(); $img.Dispose()
  $pack=New-Object "$mm.Mod.FlagrumModPack"; $pack.Mods.Add($fm); $path="$OutDir\dist\$($mod.File).fmod"; $pack.Write($path)

  # Read everything back from the finished file.
  $test=New-Object "$mm.Mod.FlagrumModPack" $path
  try{
    $test.Read($path,[ReadOnlyFactory]::new()); $r=$test.Mods[0]
    if($r.Metadata.Guid -ne $mod.Guid -or $r.Metadata.Archives.Count -ne $archives.Count -or $r.FileTable.Count -ne $archives.Count){throw 'Metadata mismatch'}
    "== $($mod.Name)`n$path  $((Get-Item $path).Length) bytes  SHA-256 $((Get-FileHash $path).Hash)"
    foreach($ra in $r.Metadata.Archives){
      $w=$payload[$ra.RelativePath]; if(!$w -or $ra.Instructions.Count -ne 1 -or $ra.Instructions[0].Uri -ne $w.uri){throw 'Archive list mismatch'}
      $r.Unpack($ra.Instructions[0],"$OutDir\build\$($w.leaf).check.ffg"); $v=New-Object "$mm.Mod.FmodFragment"; $v.Read("$OutDir\build\$($w.leaf).check.ffg"); $data=[byte[]]$v.GetReadableData()
      if(![Linq.Enumerable]::SequenceEqual[byte]([byte[]]$w.bytes,$data)){throw "Payload mismatch $($w.uri)"}
      $graph=ConvertTo-Graph $data; if($graph.OuterXml -cne $w.xml.OuterXml){throw "Graph changed when written $($w.uri)"}
      $graph.Save("$OutDir\build\$($w.leaf).xml")
      $n=[Flagrum.Core.Archive.EbonyArchive]::new($w.dst); $o=[Flagrum.Core.Archive.EbonyArchive]::new($w.src)
      try{
        if($n.Files.Count -ne $o.Files.Count){throw 'File count mismatch'}
        foreach($file in $o.Files.Values){ [byte[]]$want=$data; if($file.Uri -ne $w.uri){$want=$file.GetReadableData()}; if(![Linq.Enumerable]::SequenceEqual[byte]($want,[byte[]]$n[$file.Uri].GetReadableData())){throw "Archive content mismatch $($file.Uri)"} }
        $count=$o.Files.Count
      }finally{$n.Dispose();$o.Dispose()}
      $after=Get-Shape $graph
      foreach($k in $w.before.bodies.Keys){ if($after.bodies[$k] -cne $w.before.bodies[$k]){throw "Unintended change in $k"} }
      $added=@($after.bodies.Keys|Where-Object{!$w.before.bodies.Contains($_)}); if(Compare-Object @($w.before.nodes+$added) $after.nodes){throw 'Node list mismatch'}
      $broken=@($after.lone|Where-Object{$w.before.lone -cnotcontains $_}); if($broken.Count){throw "One-sided links: $($broken -join '; ')"}
      $diff=@(Compare-Object $w.before.links $after.links); $old=@($diff|Where-Object SideIndicator -eq '<='); $new=@($diff|Where-Object SideIndicator -eq '=>')
      "PASS $($w.leaf): $count files in archive, $($w.before.bodies.Count) nodes + $($added.Count) new, links -$($old.Count) +$($new.Count), one-sided links already in the original $($w.before.lone.Count)"
      $diff|Sort-Object SideIndicator|ForEach-Object{"$(if($_.SideIndicator -eq '<='){'-'}else{'+'}) $($_.InputObject)"}|Set-Content "$OutDir\build\$($w.leaf).diff.txt" -Encoding utf8
    }
  }finally{$test.Dispose()}
}
