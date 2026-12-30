# Test 1. One copy of FFXV, in free roam with the 1.9.1 mod. Does the game keep running when another window has focus?
# Close any open Lucis Together overlay first. Use -KeepActive to try the experimental workaround.
param([Parameter(Mandatory)][string]$App,[int]$Seconds=12,[int]$FindTimeout=120,[switch]$KeepActive)
. "$PSScriptRoot\Common.ps1"
Add-Type -AssemblyName System.Windows.Forms
$App=(Resolve-Path -LiteralPath $App).Path
$games=@(Get-Games)
if($games.Count -ne 1){throw "Start exactly one copy of FFXV first. Found $($games.Count)."}
$game=$games[0];$window=$game.MainWindowHandle
$invite=Join-Path $env:TEMP "lucis-check-$PID.txt"
$csv=Join-Path (Split-Path $App) "Copy-$($game.Id)\Movement.csv"
if(Test-Path -LiteralPath $csv){Remove-Item -LiteralPath $csv}
$overlay=Start-Overlay $App $game.Id host $invite -KeepActive:$KeepActive
$other=New-Object Windows.Forms.Form -Property @{Text='Lucis background check';Width=320;Height=120;TopMost=$true}
try{
  [void](Set-Focus $window)
  $until=(Get-Date).AddSeconds($FindTimeout)
  while((Get-RowCount $csv) -lt 5){
    if($overlay.HasExited){throw 'The overlay closed. Check that no other overlay is running.'}
    if((Get-Date) -gt $until){throw 'No script data. Load free roam with the mod enabled, then retry.'}
    Start-Sleep -Milliseconds 500
  }
  function Measure-Rate($label){
    Start-Sleep -Seconds 3   # The overlay flushes its log about every two seconds.
    $a=Get-RowCount $csv;$clock=[Diagnostics.Stopwatch]::StartNew()
    while($clock.Elapsed.TotalSeconds -lt $Seconds){[Windows.Forms.Application]::DoEvents();Start-Sleep -Milliseconds 50}
    $rate=[Math]::Round(((Get-RowCount $csv)-$a)/$clock.Elapsed.TotalSeconds,1)
    Write-Host "$label : $rate game updates per second"
    return $rate
  }
  if(!(Set-Focus $window)){Write-Warning 'Could not focus the game. Click it now.'}
  $front=Measure-Rate 'Game focused'
  $other.Show();$other.Activate()
  [void](Set-Focus $other.Handle)
  $away=[Lucis.Win]::GetForegroundWindow() -ne $window
  $back=Measure-Rate 'Game in background'
  $verdict=if(!$away -or $front -lt 1){'INCONCLUSIVE'}elseif($back -ge $front*0.5){'KEEPS RUNNING'}else{'PAUSES'}
  [pscustomobject]@{Verdict=$verdict;Focused=$front;Background=$back;KeepActive=[bool]$KeepActive}
}finally{
  $other.Dispose()
  if(!$overlay.HasExited){Stop-Process -Id $overlay.Id}
  if(Test-Path -LiteralPath $invite){Remove-Item -LiteralPath $invite}
}
