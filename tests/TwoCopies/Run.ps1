# Same-PC tests against simulated games. Needs Windows and a desktop, not FFXV.
param([ValidateSet('Background','Link','Settings')][string[]]$Part=@('Settings','Background','Link'))
$ErrorActionPreference='Stop'
$root=Split-Path (Split-Path $PSScriptRoot);$tools="$root\tools\two-copies"
$work=Join-Path $env:TEMP "lucis-two-$PID"
$game="$work\game";$data="$game\datas\level\world\worldshare";$src="$work\src"
New-Item -ItemType Directory -Force $data,$src,"$work\app" | Out-Null
$csc="$env:windir\Microsoft.NET\Framework64\v4.0.30319\csc.exe"
& $csc /nologo /target:winexe /platform:x64 "/out:$game\ffxv_s.exe" "$PSScriptRoot\FakeGame.cs"
if($LASTEXITCODE){throw 'Fake game build failed'}
# The overlay only accepts the real game archive. This private build expects a stand-in file instead.
Set-Content "$data\worldshare_buddy.earc" 'stand-in'
$real='53C634A6F69B5C148999303D5664E447915DE05E4D02C415EF04AF7C891B1276'
Copy-Item "$root\src\*.cs" $src
$party=[IO.File]::ReadAllText("$src\Party.cs")
if(!$party.Contains($real)){throw 'Archive check not found'}
[IO.File]::WriteAllText("$src\Party.cs",$party.Replace($real,(Get-FileHash "$data\worldshare_buddy.earc").Hash))
$app="$work\app\LucisTogether.exe"
& $csc /nologo /target:winexe /platform:x64 "/out:$app" (Get-ChildItem $src -Filter *.cs).FullName
if($LASTEXITCODE){throw 'Overlay build failed'}
function Start-Fake($name,$pauses){
  $list="`"$work\$name.csv`" 200";if($pauses){$list+=' --pause'}
  $p=Start-Process "$game\ffxv_s.exe" -ArgumentList $list -PassThru
  for($i=0;$i -lt 50 -and !$p.MainWindowHandle;$i++){Start-Sleep -Milliseconds 100;$p.Refresh()}
  return $p
}
function Stop-Mine($list){foreach($p in $list){if($p -and !$p.HasExited){Stop-Process -Id $p.Id;$p.WaitForExit()}}}
function Expect($got,$want,$what){if($got -ne $want){throw "$what : expected $want, got $got"};"PASS $what : $got"}

if($Part -contains 'Settings'){
  $folder="$work\saves\7656\savestorage";New-Item -ItemType Directory -Force "$folder\gameplay\slot0" | Out-Null
  $ini="$folder\GraphicsConfig.ini"
  [IO.File]::WriteAllText($ini,"[BasicSettings]`r`nDisplayResolutionWH=1920x1080`r`nGraphicsPreset=4`r`n`r`n[DisplaySettings]`r`nCurrentDisplay=0`r`n")
  Set-Content "$folder\gameplay\slot0\gameplay0.save" 'save'
  $old=(Get-FileHash $ini).Hash
  1..2 | ForEach-Object {& "$tools\LowGraphics.ps1" -SaveRoot "$work\saves" -BackupRoot "$work\backup" | Out-Null;Start-Sleep -Milliseconds 1100}
  $text=[IO.File]::ReadAllText($ini)
  Expect ($text -match 'DisplayResolutionWH=1280x720' -and $text -match 'CurrentDisplay=0' -and $text -match '\[DisplaySettings\]') $true 'light settings'
  Expect @(Get-ChildItem "$work\backup" -Recurse -Filter gameplay0.save).Count 2 'save backups'
  & "$tools\LowGraphics.ps1" -SaveRoot "$work\saves" -BackupRoot "$work\backup" -Restore | Out-Null
  Expect (Get-FileHash $ini).Hash $old 'settings restored'
}
if($Part -contains 'Background'){
  foreach($case in @(@{p=$false;k=$false;w='KEEPS RUNNING'},@{p=$true;k=$false;w='PAUSES'},@{p=$true;k=$true;w='KEEPS RUNNING'})){
    $fake=Start-Fake 'one' $case.p
    try{
      $r=& "$tools\CheckBackground.ps1" -App $app -Seconds 6 -FindTimeout 40 -KeepActive:$case.k
      Expect $r.Verdict $case.w "background pause=$($case.p) keepactive=$($case.k)"
    }finally{Stop-Mine @($fake)}
  }
}
if($Part -contains 'Link'){
  $a=Start-Fake 'a' $false;$second=$null
  try{
    $s=& "$tools\CheckSecondCopy.ps1" -GameExe "$game\ffxv_s.exe" -FlagrumDir $work -Seconds 5
    Expect $s.Verdict 'TWO COPIES RUNNING' 'second copy check'
    Stop-Process -Id $s.SecondId
  }finally{Stop-Mine @($a)}
  # Worst case: both copies pause without focus, and only the workaround keeps both alive.
  $a=Start-Fake 'a' $true;Start-Sleep 1;$b=Start-Fake 'b' $true;$r=$null
  try{
    $r=& "$tools\LinkCopies.ps1" -App $app -Seconds 60 -KeepActive
    if($r.Verdict -ne 'LINKED BOTH WAYS'){$r.HostLog,$r.JoinLog | ForEach-Object {if(Test-Path $_){Get-Content $_ -Tail 15}}}
    Expect $r.Verdict 'LINKED BOTH WAYS' 'two copies on 127.0.0.1'
    Start-Sleep 10
    $x=Import-Csv "$work\a.csv" | Select-Object -Last 60;$y=Import-Csv "$work\b.csv" | Select-Object -Last 60
    # Each companion should track the real player from the other copy, matched by wall clock.
    $worst=0
    foreach($h in $x){
      $j=$y | Sort-Object {[Math]::Abs([double]$_.utc_ms-[double]$h.utc_ms)} | Select-Object -First 1
      if([Math]::Abs([double]$j.utc_ms-[double]$h.utc_ms) -gt 100){continue}
      foreach($who in 'noctis','gladio'){
        $d=[Math]::Sqrt([Math]::Pow([double]$h."${who}_x"-[double]$j."${who}_x",2)+[Math]::Pow([double]$h."${who}_z"-[double]$j."${who}_z",2))
        if($d -gt $worst){$worst=$d}
      }
    }
    Expect (@($y | Where-Object role -eq gladio).Count) 60 'joiner plays Gladio'
    "Worst position gap $([Math]::Round($worst,3)) units"
    Expect ($worst -gt 0 -and $worst -lt 0.6) $true 'companions track'
  }finally{
    if($r){foreach($id in $r.HostOverlay,$r.JoinOverlay){Stop-Process -Id $id -ErrorAction Ignore}}
    Stop-Mine @($a,$b)
  }
}
'PASS two-copies tests'
