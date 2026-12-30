# Shared helpers. Reads process and window state. Never edits the game, Steam or Flagrum.
$ErrorActionPreference='Stop'
if(!('Lucis.Win' -as [type])){Add-Type -Namespace Lucis -Name Win -MemberDefinition @'
[DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
[DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr w);
[DllImport("user32.dll")] public static extern bool BringWindowToTop(IntPtr w);
[DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr w,out uint pid);
[DllImport("user32.dll")] public static extern bool AttachThreadInput(uint a,uint b,bool on);
[DllImport("kernel32.dll")] public static extern uint GetCurrentThreadId();
[DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr w,IntPtr after,int x,int y,int cx,int cy,uint flags);
'@}
function Get-Games { @(Get-Process ffxv_s -ErrorAction Ignore | Sort-Object StartTime) }
function Set-Focus([IntPtr]$Window){
  $me=[Lucis.Win]::GetCurrentThreadId();$owner=[uint32]0
  $front=[Lucis.Win]::GetWindowThreadProcessId([Lucis.Win]::GetForegroundWindow(),[ref]$owner)
  $joined=$front -ne 0 -and $front -ne $me -and [Lucis.Win]::AttachThreadInput($me,$front,$true)
  [void][Lucis.Win]::SetForegroundWindow($Window);[void][Lucis.Win]::BringWindowToTop($Window)
  if($joined){[void][Lucis.Win]::AttachThreadInput($me,$front,$false)}
  Start-Sleep -Milliseconds 400
  return [Lucis.Win]::GetForegroundWindow() -eq $Window
}
function Get-RowCount([string]$Path){
  if(!(Test-Path -LiteralPath $Path)){return 0}
  # The overlay keeps the file open for writing, so allow shared writes here.
  $stream=[IO.File]::Open($Path,'Open','Read','ReadWrite')
  $reader=New-Object IO.StreamReader($stream)
  try{$n=0;while($null -ne $reader.ReadLine()){$n++};return [Math]::Max(0,$n-1)}finally{$reader.Dispose()}
}
function Start-Overlay([string]$App,[int]$GameId,[string]$Role,[string]$Invite,[switch]$KeepActive){
  $list="--local --pid $GameId --role $Role --invite `"$Invite`""
  if($KeepActive){$list+=' --keep-active'}
  Start-Process -FilePath $App -WorkingDirectory (Split-Path $App) -ArgumentList $list -PassThru
}
