# Test 3. Two modded copies are in free roam on this PC. Place them side by side and link them over 127.0.0.1.
# The older copy hosts as Noctis and the newer one joins as Gladio. Do not save in either copy.
param([Parameter(Mandatory)][string]$App,[int]$Seconds=90,[switch]$KeepActive,[switch]$KeepLayout)
. "$PSScriptRoot\Common.ps1"
Add-Type -AssemblyName System.Windows.Forms
$App=(Resolve-Path -LiteralPath $App).Path
$games=@(Get-Games)
if($games.Count -ne 2){throw "Two copies are needed. Found $($games.Count)."}
if(!$KeepLayout){
  $area=[Windows.Forms.Screen]::PrimaryScreen.WorkingArea;$half=[int]($area.Width/2)
  for($i=0;$i -lt 2;$i++){
    # 0x15 keeps size and order and does not take focus.
    [void][Lucis.Win]::SetWindowPos($games[$i].MainWindowHandle,[IntPtr]::Zero,$area.Left+$i*$half,$area.Top,0,0,0x15)
  }
}
$invite=Join-Path $env:TEMP "lucis-link-$PID.txt"
$roles='host','join';$logs=@();$apps=@()
for($i=0;$i -lt 2;$i++){
  $folder=Join-Path (Split-Path $App) "Copy-$($games[$i].Id)"
  $logs+=Join-Path $folder 'Session.log'
  if(Test-Path -LiteralPath $logs[$i]){Remove-Item -LiteralPath $logs[$i]}
  $apps+=Start-Overlay $App $games[$i].Id $roles[$i] $invite -KeepActive:$KeepActive
}
function Read-Log($path){
  if(!(Test-Path -LiteralPath $path)){return @()}
  $reader=New-Object IO.StreamReader([IO.File]::Open($path,'Open','Read','ReadWrite'))
  try{@($reader.ReadToEnd() -split "`r?`n")}finally{$reader.Dispose()}
}
$clock=[Diagnostics.Stopwatch]::StartNew();$linked=$false
while($clock.Elapsed.TotalSeconds -lt $Seconds -and !$linked){
  Start-Sleep -Seconds 1
  if($apps[0].HasExited -or $apps[1].HasExited){throw 'An overlay closed early. Read its message or Session.log.'}
  $linked=@($logs | Where-Object {@(Read-Log $_) -match ' ack=[1-9]\d* .* paired$'}).Count -eq 2
}
if(Test-Path -LiteralPath $invite){Remove-Item -LiteralPath $invite}
[pscustomobject]@{Verdict=$(if($linked){'LINKED BOTH WAYS'}else{'NOT LINKED'});HostLog=$logs[0];JoinLog=$logs[1];HostOverlay=$apps[0].Id;JoinOverlay=$apps[1].Id}
