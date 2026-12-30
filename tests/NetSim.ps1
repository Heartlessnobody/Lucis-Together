# Two simulated players on a set of poor networks. Needs no game, lobby or real network.
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot
New-Item -ItemType Directory -Force "$root/work" |Out-Null
$files='src/Pose.cs','src/LinkWire.cs','src/PartyLink.cs','src/Pilot.cs','tests/NetSim.cs' |ForEach-Object {Join-Path $root $_}
& "$env:windir\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo /optimize+ "/out:$root\work\NetSim.exe" $files
if($LASTEXITCODE){throw 'Simulator compile failed'}
& "$root/work/NetSim.exe" @args
if($LASTEXITCODE){throw 'Network simulation failed'}
