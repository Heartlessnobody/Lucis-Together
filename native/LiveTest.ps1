# Installs or removes the native test DLL and reads its result. It never starts,
# stops or controls the game, and never replaces a dinput8.dll it did not install.
#   ./LiveTest.ps1 -GameDir <folder with ffxv_s.exe> -Mode probe     install (or demo, moves, roam, ground, far, swap, fight, world, clock, leave, go, story, party, smooth, all, short, lobby)
#   ./LiveTest.ps1 -GameDir <folder> -Wait 300                       wait for a result
#   ./LiveTest.ps1 -GameDir <folder> -Remove                         undo
# While it waits, it saves a picture of the game window at each SHOT mark in the log.
# At each FILM mark it saves twelve pictures from about a second as one sheet.
# -Character plays that party member in the fight check.
# -Way uses only that way to change character.
# -Trace logs every update, with the companion's facing if it can be read.
# -Try 2 or 3, with -Mode story: another content of the co-op folder, see STORY-TEST.md.
# -Solo, with -Mode lobby: when a session starts, everybody but Noctis is sent away, as in a solo chapter, and then the mod has to bring the players' characters back.
# -Mode join or host with -Invite plays with that invite without the menu, for a scripted player on the same PC.
# -EndAfter leaves the session that many seconds after a save has loaded.
# -Loopback adds 127.0.0.1 to the lobby, for a scripted player on the same PC.
param([Parameter(Mandatory)][string]$GameDir,[ValidateSet('probe','demo','moves','roam','ground','far','swap','fight','world','clock','leave','go','story','party','smooth','all','short','lobby','join','host')][string]$Mode,[int]$Wait,[ValidateSet('Noctis','Gladiolus','Prompto','Ignis')][string]$Character,[switch]$Remove,[switch]$Loopback,[switch]$Trace,[switch]$Solo,[string]$Invite,[int]$EndAfter,[ValidateSet(1,2,3)][int]$Try=1,[ValidateSet('switch','full','direct','party')][string]$Way)
$ErrorActionPreference='Stop'
$game=Join-Path $GameDir 'ffxv_s.exe'
if(!(Test-Path -LiteralPath $game)){throw "ffxv_s.exe is not in $GameDir"}
$dll=Join-Path $GameDir 'dinput8.dll';$ini=Join-Path $GameDir 'LucisTogether.ini';$log=Join-Path $GameDir 'LucisTogether.log';$points=Join-Path $GameDir 'LucisTogether-points.txt'
$source=Join-Path $PSScriptRoot 'dinput8.dll'
if(!(Test-Path -LiteralPath $source)){$source=Join-Path $PSScriptRoot 'out/dinput8.dll'}
# Mode story: every file FFXV keeps for this Windows user, and Steam's copies, by content. Only read.
$coop=Join-Path $env:USERPROFILE 'LucisTogether';$list=Join-Path $PSScriptRoot 'own-files-before.csv'
function Get-OwnFile{
  $places=@(Join-Path $env:USERPROFILE 'Documents/My Games/FINAL FANTASY XV/Steam');$steam=(Get-ItemProperty 'HKCU:/Software/Valve/Steam' -ErrorAction Ignore).SteamPath
  if($steam){$places+=@(Get-ChildItem -LiteralPath (Join-Path $steam 'userdata') -Directory -ErrorAction Ignore|ForEach-Object{Join-Path $_.FullName '637650/remote'})}
  foreach($p in $places){if(Test-Path -LiteralPath $p){Get-ChildItem -LiteralPath $p -Recurse -File|ForEach-Object{[pscustomobject]@{Path=$_.FullName;Hash=(Get-FileHash -LiteralPath $_.FullName).Hash}}}}
}
function Compare-OwnFile{
  if(!(Test-Path -LiteralPath $list)){return}
  $was=@{};Import-Csv -LiteralPath $list|ForEach-Object{$was[$_.Path]=$_.Hash};$total=$was.Count;$n=0;$bad=0
  foreach($f in Get-OwnFile){$old=$was[$f.Path];$was.Remove($f.Path);if($old -ne $f.Hash){$n++;if($f.Path -match '[\\/]gameplay[\\/]'){$bad++};"  $(if($old){'changed'}else{'new'}): $($f.Path)"}}
  foreach($p in $was.Keys){$n++;if($p -match '[\\/]gameplay[\\/]'){$bad++};"  gone: $p"}
  "Own files compared by content with before the first start: $total, differences: $n, of them in saves: $bad$(if($bad){'. FAIL'})"
}
if($Mode -or $Remove){
  if(Get-Process ffxv_s -ErrorAction Ignore){throw 'Close FFXV first.'}
  if(Test-Path -LiteralPath $dll){
    if(!(Test-Path -LiteralPath $source) -or (Get-FileHash -LiteralPath $dll).Hash -ne (Get-FileHash -LiteralPath $source).Hash){throw 'A different dinput8.dll is already in the game folder. If it is an older test build, remove it with the script it came with. Nothing was changed.'}
    Remove-Item -LiteralPath $dll
  }
  foreach($f in $ini,$log,(Join-Path $GameDir 'LucisTogether-previous.log'),(Join-Path $GameDir 'LucisTogether-invite.txt'),(Join-Path $GameDir 'LucisTogether-story-once.txt'),$points){if(Test-Path -LiteralPath $f){Remove-Item -LiteralPath $f}}
  if($Remove){
    if(Test-Path -LiteralPath $list){ # this script ran the story check: its co-op copy goes, the backup stays
      Compare-OwnFile
      foreach($f in 'Documents','AppData','next-start','own-files.txt','earlier-co-op-saves'){$p=Join-Path $coop $f;if(Test-Path -LiteralPath $p){Remove-Item -LiteralPath $p -Recurse}}
      Remove-Item -LiteralPath $list
      if(Test-Path -LiteralPath $coop){"The backup of your saves stays in $coop."}
    }
    'Removed the test DLL, its ini and its logs.';return}
  if($Mode -eq 'story'){
    if(Test-Path -LiteralPath (Join-Path $coop 'Documents')){throw "$coop already holds a co-op story. Move it away first. Nothing was started."}
    $own=@(Get-OwnFile);$own|Export-Csv -LiteralPath $list -NoTypeInformation -Encoding UTF8;"Noted the content of $($own.Count) of your own files."
  }
  if($Mode -in 'ground','far'){Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'LucisTogether-points.txt') -Destination $points}
  Copy-Item -LiteralPath $source -Destination $dll
  Set-Content -LiteralPath $ini -Value "[LucisTogether]`r`nMode=$Mode$(if($Character){"`r`nCharacter=$Character"})$(if($Loopback){"`r`nSecondCopy=1"})$(if($Trace){"`r`nTrace=1"})$(if($Solo){"`r`nKeepParty=1`r`nTestSolo=1"})$(if($Invite){"`r`nInvite=$Invite`r`nSecondCopy=1"})$(if($EndAfter){"`r`nEndAfter=$EndAfter"})$(if($Way){"`r`nWay=$Way"})$(if($Mode -eq 'story'){"`r`nTry=$Try"})" -Encoding Ascii
  "Installed in $Mode mode. Launch with the usual shortcut, load the spare save and stay in the game window."
}
if($Wait){
  $until=(Get-Date).AddSeconds($Wait);$taken=@{};$shots=Join-Path $PSScriptRoot 'shots'
  function Save-Shot($name){
    try{
      if(!('LtShot' -as [type])){
        Add-Type -AssemblyName System.Drawing
        Add-Type 'using System;using System.Runtime.InteropServices;public static class LtShot{public struct R{public int l,t,r,b;}[DllImport("user32.dll")]public static extern bool GetWindowRect(IntPtr w,out R r);[DllImport("user32.dll")]public static extern bool SetProcessDPIAware();}'
        [void][LtShot]::SetProcessDPIAware()
      }
      $w=(Get-Process ffxv_s).MainWindowHandle;$r=New-Object LtShot+R;[void][LtShot]::GetWindowRect($w,[ref]$r)
      New-Item -ItemType Directory -Force $shots|Out-Null
      $b=New-Object Drawing.Bitmap ($r.r-$r.l),($r.b-$r.t);$g=[Drawing.Graphics]::FromImage($b)
      $g.CopyFromScreen($r.l,$r.t,0,0,$b.Size);$b.Save((Join-Path $shots "$name.png"));$g.Dispose();$b.Dispose()
    }catch{"No picture for ${name}: $_"}
  }
  function Save-Film($name){
    try{
      if(!('LtShot' -as [type])){Save-Shot 'ready'}
      $w=(Get-Process ffxv_s).MainWindowHandle;$r=New-Object LtShot+R;[void][LtShot]::GetWindowRect($w,[ref]$r)
      # The middle of the picture, where the companion walks.
      $wide=$r.r-$r.l;$high=[int](($r.b-$r.t)*0.6);$top=$r.t+[int](($r.b-$r.t)*0.3)
      $frames=@();$clock=[Diagnostics.Stopwatch]::StartNew();$times=@()
      foreach($i in 0..11){
        $b=New-Object Drawing.Bitmap $wide,$high;$g=[Drawing.Graphics]::FromImage($b)
        $g.CopyFromScreen($r.l,$top,0,0,$b.Size);$g.Dispose();$frames+=$b;$times+=$clock.ElapsedMilliseconds
        $rest=80*($i+1)-$clock.ElapsedMilliseconds;if($rest -gt 0){Start-Sleep -Milliseconds $rest}
      }
      New-Item -ItemType Directory -Force $shots|Out-Null
      $sheet=New-Object Drawing.Bitmap ($wide*3),($high*4);$g=[Drawing.Graphics]::FromImage($sheet);$font=New-Object Drawing.Font 'Arial',20
      foreach($i in 0..11){$x=($i%3)*$wide;$y=[int][Math]::Floor($i/3)*$high;$g.DrawImageUnscaled($frames[$i],$x,$y);$g.DrawString("$($times[$i]) ms",$font,[Drawing.Brushes]::Yellow,$x+10,$y+10);$frames[$i].Dispose()}
      $g.Dispose();$sheet.Save((Join-Path $shots "$name.jpg"),[Drawing.Imaging.ImageFormat]::Jpeg);$sheet.Dispose()
    }catch{"No film for ${name}: $_"}
  }
  while((Get-Date) -lt $until){
    if(Test-Path -LiteralPath $log){
      $text=Get-Content -LiteralPath $log -Raw
      foreach($m in [regex]::Matches("$text",'FILM (\S+)')){$n=$m.Groups[1].Value;if(!$taken[$n]){$taken[$n]=1;Save-Film $n}}
      foreach($m in [regex]::Matches("$text",'SHOT (\S+)')){$n=$m.Groups[1].Value;if(!$taken[$n]){$taken[$n]=1;Save-Shot $n}}
      $end=if($text -match 'mode all'){'ALL DONE|STOP:'}elseif($text -match 'mode short'){'SHORT DONE|STOP:'}elseif($text -match 'mode story'){'STORY DONE|STOP:'}else{'PROBE PASS|DEMO DONE|MOVES DONE|ROAM DONE|GROUND DONE|FAR DONE|SWAPS DONE|FIGHT DONE|WORLD DONE|CLOCK DONE|LEAVE DONE|GO DONE|STORY DONE|PARTY DONE|SMOOTH DONE|STOP:'}
      if($text -match $end){
        # Modes go and party: saving is off from the first trip or party change on, so no save file may be newer.
        if($text -match 'mode (go|party)' -and $text -match '(?m)^(\d\d:\d\d:\d\d)\S* (TRAVEL: going|PARTY 0)'){
          $from=[datetime]::Today.Add([timespan]$Matches[1]);if($from -gt (Get-Date)){$from=$from.AddDays(-1)}
          Start-Sleep 5;$saves=Join-Path ([Environment]::GetFolderPath('MyDocuments')) 'My Games/FINAL FANTASY XV'
          $new=@(Get-ChildItem -LiteralPath $saves -Recurse -File -ErrorAction Ignore|Where-Object LastWriteTime -gt $from)
          "Files changed in the save folder since the first trip or party change: $($new.Count)";$new|ForEach-Object{"  $($_.LastWriteTime.ToString('HH:mm:ss')) $($_.Name)"}
        }
        if($text -match 'mode story'){Compare-OwnFile}
        ($text -split "`r?`n"|Where-Object {$_ -notmatch '^\S+ ([DGRST]|FRAMES \S+ raw)[ :]'}) -join "`n";return}
    }
    Start-Sleep -Milliseconds 150
  }
  $p=Get-Process ffxv_s -ErrorAction Ignore
  if($p){"dinput8 loaded from: $(($p.Modules|Where-Object ModuleName -eq 'dinput8.dll').FileName -join ', ')"}
  if(Test-Path -LiteralPath $log){Get-Content -LiteralPath $log -Tail 60}else{'No log: the game did not load the DLL.'}
}
