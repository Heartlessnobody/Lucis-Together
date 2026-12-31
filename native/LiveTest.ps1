# Installs or removes the native test DLL and reads its result. It never starts,
# stops or controls the game, and never replaces a dinput8.dll it did not install.
#   ./LiveTest.ps1 -GameDir <folder with ffxv_s.exe> -Mode probe     install (or demo, lobby)
#   ./LiveTest.ps1 -GameDir <folder> -Wait 300                       wait for a result
#   ./LiveTest.ps1 -GameDir <folder> -Remove                         undo
# -Loopback adds 127.0.0.1 to the lobby, for a scripted player on the same PC.
param([Parameter(Mandatory)][string]$GameDir,[ValidateSet('probe','demo','lobby')][string]$Mode,[int]$Wait,[switch]$Remove,[switch]$Loopback)
$ErrorActionPreference='Stop'
$game=Join-Path $GameDir 'ffxv_s.exe'
if(!(Test-Path -LiteralPath $game)){throw "ffxv_s.exe is not in $GameDir"}
$dll=Join-Path $GameDir 'dinput8.dll';$ini=Join-Path $GameDir 'LucisTogether.ini';$log=Join-Path $GameDir 'LucisTogether.log'
$source=Join-Path $PSScriptRoot 'dinput8.dll'
if(!(Test-Path -LiteralPath $source)){$source=Join-Path $PSScriptRoot 'out/dinput8.dll'}
if($Mode -or $Remove){
  if(Get-Process ffxv_s -ErrorAction Ignore){throw 'Close FFXV first.'}
  if(Test-Path -LiteralPath $dll){
    if(!(Test-Path -LiteralPath $source) -or (Get-FileHash -LiteralPath $dll).Hash -ne (Get-FileHash -LiteralPath $source).Hash){throw 'A different dinput8.dll is already in the game folder. If it is an older test build, remove it with the script it came with. Nothing was changed.'}
    Remove-Item -LiteralPath $dll
  }
  foreach($f in $ini,$log,(Join-Path $GameDir 'LucisTogether-previous.log'),(Join-Path $GameDir 'LucisTogether-invite.txt')){if(Test-Path -LiteralPath $f){Remove-Item -LiteralPath $f}}
  if($Remove){'Removed the test DLL, its ini and its logs.';return}
  Copy-Item -LiteralPath $source -Destination $dll
  Set-Content -LiteralPath $ini -Value "[LucisTogether]`r`nMode=$Mode$(if($Loopback){"`r`nSecondCopy=1"})" -Encoding Ascii
  "Installed in $Mode mode. Launch with the usual shortcut, load the spare save and stay in the game window."
}
if($Wait){
  $until=(Get-Date).AddSeconds($Wait)
  while((Get-Date) -lt $until){
    if(Test-Path -LiteralPath $log){
      $text=Get-Content -LiteralPath $log -Raw
      if($text -match 'PROBE PASS|DEMO DONE|STOP:'){$text;return}
    }
    Start-Sleep 2
  }
  $p=Get-Process ffxv_s -ErrorAction Ignore
  if($p){"dinput8 loaded from: $(($p.Modules|Where-Object ModuleName -eq 'dinput8.dll').FileName -join ', ')"}
  if(Test-Path -LiteralPath $log){Get-Content -LiteralPath $log -Tail 60}else{'No log: the game did not load the DLL.'}
}
