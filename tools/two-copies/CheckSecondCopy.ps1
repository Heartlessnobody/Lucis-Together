# Test 2. With one copy already running, start the game program again and watch what happens.
# This second copy loads no mods. It only answers whether the game and Steam allow two copies.
# Steam must be running and signed in to the account that owns the game. Nothing is patched or bypassed.
param([Parameter(Mandatory)][string]$GameExe,[Parameter(Mandatory)][string]$FlagrumDir,[int]$Seconds=90)
. "$PSScriptRoot\Common.ps1"
$GameExe=(Resolve-Path -LiteralPath $GameExe).Path
$FlagrumDir=(Resolve-Path -LiteralPath $FlagrumDir).Path
$before=@(Get-Games | ForEach-Object Id)
if($before.Count -ne 1){throw "Start exactly one copy of FFXV first. Found $($before.Count)."}
# Flagrum starts the game from its own folder, so do the same here.
$second=Start-Process -FilePath $GameExe -WorkingDirectory $FlagrumDir -PassThru
$clock=[Diagnostics.Stopwatch]::StartNew();$last=''
while($clock.Elapsed.TotalSeconds -lt $Seconds){
  $second.Refresh()
  $now=if($second.HasExited){"exited with code $($second.ExitCode)"}else{"running, window '$($second.MainWindowTitle)', $([Math]::Round($second.WorkingSet64/1MB)) MB"}
  if(($now -replace ', \d+ MB$','') -ne $last){Write-Host ('{0,4:N0}s  {1}' -f $clock.Elapsed.TotalSeconds,$now);$last=$now -replace ', \d+ MB$',''}
  if($second.HasExited){break}
  Start-Sleep -Milliseconds 500
}
$first=[bool](Get-Process -Id $before[0] -ErrorAction Ignore)
$verdict=if($second.HasExited){'BLOCKED OR HANDED OVER'}elseif($second.MainWindowTitle -like 'FINAL FANTASY XV*'){'TWO COPIES RUNNING'}else{'CHECK THE SCREEN'}
[pscustomobject]@{Verdict=$verdict;FirstStillRunning=$first;SecondId=$second.Id;AllCopies=(@(Get-Games | ForEach-Object Id) -join ', ')}
if(!$second.HasExited){Write-Host 'Close the second copy from its own window when finished.'}
