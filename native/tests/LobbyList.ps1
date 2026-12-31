# Windows only: the lobby's open address list must stay on top of the lobby.
# Wine keeps it on top either way, so run.py cannot catch this.
param([Parameter(Mandatory)][string]$Folder)
$ErrorActionPreference='Stop'
Add-Type @'
using System;using System.Runtime.InteropServices;
public static class LtUi{
 public struct R{public int l,t,r,b;}
 public struct P{public int x,y;}
 [StructLayout(LayoutKind.Sequential)]public struct C{public int size;public R item,button;public int state;public IntPtr combo,edit,list;}
 [DllImport("user32.dll",CharSet=CharSet.Unicode)]public static extern IntPtr FindWindowW(string c,string t);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)]public static extern IntPtr FindWindowExW(IntPtr p,IntPtr a,string c,string t);
 [DllImport("user32.dll")]public static extern bool IsWindowVisible(IntPtr w);
 [DllImport("user32.dll")]public static extern bool GetWindowRect(IntPtr w,out R r);
 [DllImport("user32.dll")]public static extern bool GetComboBoxInfo(IntPtr w,ref C c);
 [DllImport("user32.dll")]public static extern IntPtr SendMessageW(IntPtr w,int m,IntPtr a,IntPtr b);
 [DllImport("user32.dll")]public static extern IntPtr WindowFromPoint(P p);
 [DllImport("user32.dll")]public static extern bool SetCursorPos(int x,int y);
 [DllImport("user32.dll")]public static extern void mouse_event(int f,int x,int y,int d,IntPtr e);
}
'@
$dir=Join-Path $env:RUNNER_TEMP 'lobby';New-Item -ItemType Directory $dir|Out-Null
Copy-Item "$Folder\ffxv_s.exe","$Folder\dinput8.dll" $dir
Set-Content "$dir\LucisTogether.ini" "[LucisTogether]`r`nCheckGame=0`r`nSecondCopy=1" -Encoding Ascii
$game=Start-Process "$dir\ffxv_s.exe" '--seconds 60 --window 700 --walk 0' -WorkingDirectory $dir -PassThru -RedirectStandardOutput "$dir\out.txt" -WindowStyle Hidden
try{
  $lobby=[IntPtr]::Zero
  for($i=0;$i -lt 40 -and !($lobby -ne [IntPtr]::Zero -and [LtUi]::IsWindowVisible($lobby));$i++){
    Start-Sleep -Milliseconds 500
    if($i%6 -eq 5){[void][LtUi]::SetCursorPos(30,650);[LtUi]::mouse_event(2,0,0,0,[IntPtr]::Zero);[LtUi]::mouse_event(4,0,0,0,[IntPtr]::Zero)}
    $lobby=[LtUi]::FindWindowW('LucisTogetherLobby','Lucis Together')
  }
  if(![LtUi]::IsWindowVisible($lobby)){throw 'The lobby did not open.'}
  $combo=[LtUi]::FindWindowExW($lobby,[IntPtr]::Zero,'ComboBox',$null)
  $c=New-Object LtUi+C;$c.size=[Runtime.InteropServices.Marshal]::SizeOf($c)
  if(![LtUi]::GetComboBoxInfo($combo,[ref]$c)){throw 'No address list.'}
  [void][LtUi]::SendMessageW($combo,0x14F,[IntPtr]1,[IntPtr]::Zero) # CB_SHOWDROPDOWN
  Start-Sleep -Milliseconds 800                                     # several lobby updates
  $r=New-Object LtUi+R;[void][LtUi]::GetWindowRect($c.list,[ref]$r)
  $p=New-Object LtUi+P;$p.x=[int](($r.l+$r.r)/2);$p.y=[int](($r.t+$r.b)/2)
  $top=[LtUi]::WindowFromPoint($p)
  "list $($c.list) visible $([LtUi]::IsWindowVisible($c.list)) at $($r.l),$($r.t),$($r.r),$($r.b); on top there: $top; lobby $lobby"
  if($top -ne $c.list){throw 'The lobby covers its open address list.'}
  'PASS open address list stays above the lobby'
}finally{if(!$game.HasExited){$game.Kill()}}
