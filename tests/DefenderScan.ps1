# Scans the built app, and optionally a published release, with Microsoft Defender.
# Reports only. It changes nothing in the files and adds no exclusions for them.
# Meant for a throwaway GitHub machine: it updates Defender and turns its protection on.
param([string]$Release)
$ErrorActionPreference='Stop'
if(!$env:GITHUB_ACTIONS){throw 'This script changes Defender settings. Run it on GitHub Actions only.'}
Set-Location (Split-Path $PSScriptRoot)
$mp=Get-ChildItem "$env:ProgramData\Microsoft\Windows Defender\Platform\*\MpCmdRun.exe" -ErrorAction SilentlyContinue | Sort-Object FullName | Select-Object -Last 1 -ExpandProperty FullName
if(!$mp){$mp="$env:ProgramFiles\Windows Defender\MpCmdRun.exe"}
# GitHub's machines exclude whole drives, which would make every scan pass.
$pref=Get-MpPreference
"Exclusions on this machine: $($pref.ExclusionPath -join ', ')"
foreach($path in $pref.ExclusionPath){Remove-MpPreference -ExclusionPath $path}
Set-MpPreference -MAPSReporting Advanced -SubmitSamplesConsent NeverSend -CloudBlockLevel Default -DisableArchiveScanning $false
try{Update-MpSignature}catch{"Signature update: $_"}
# The update restarts Defender, and its commands fail until it is back.
$state=$null
for($i=0;$i -lt 30 -and !($state -and $state.AMServiceEnabled);$i++){
    Start-Sleep 10
    try{Start-Service WinDefend -ErrorAction Stop}catch{}
    try{$state=Get-MpComputerStatus -ErrorAction Stop}catch{"Waiting for Defender: $_"}
}
if(!$state){throw 'Defender did not come back after its update.'}
$mp=Get-ChildItem "$env:ProgramData\Microsoft\Windows Defender\Platform\*\MpCmdRun.exe" -ErrorAction SilentlyContinue | Sort-Object FullName | Select-Object -Last 1 -ExpandProperty FullName
if(!$mp){$mp="$env:ProgramFiles\Windows Defender\MpCmdRun.exe"}
& $mp -ValidateMapsConnection
"Engine $($state.AMEngineVersion), signatures $($state.AntivirusSignatureVersion), real-time $($state.RealTimeProtectionEnabled), service $($state.AMServiceEnabled)"
if(!$state.AMServiceEnabled){throw 'Defender is not running, so a scan would prove nothing.'}
$failed=$false
function Scan([string]$name,[string]$path){
    $path=(Resolve-Path $path).Path
    $out=& $mp -Scan -ScanType 3 -File $path -DisableRemediation | Out-String
    $code=$LASTEXITCODE
    "--- $name  exit $code  SHA-256 $((Get-FileHash $path).Hash)"
    $out.Trim()
    $script:last=$code
}
# Harmless industry test file. Defender must catch it, or the clean results mean nothing.
$eicar="$env:RUNNER_TEMP\eicar.txt"
[IO.File]::WriteAllText($eicar,('X5O!P%@AP[4\PZX54(P^)7CC)7}$'+'EICAR-STANDARD-ANTIVIRUS-TEST-FILE!$H+H*'))
$caught=$false
try{Scan 'control file' $eicar;$caught=$last -eq 2}catch{"Control file blocked: $_";$caught=$true}
if(!$caught){throw 'Defender missed the control file.'}
Scan 'this build' dist/LucisTogether.exe
if($last){$failed=$true}
if($Release){
    $dir="$env:RUNNER_TEMP\release"
    gh release download $Release --dir $dir --repo $env:GITHUB_REPOSITORY
    foreach($zip in Get-ChildItem $dir -Filter *.zip){
        Scan "$Release $($zip.Name)" $zip.FullName
        Expand-Archive $zip.FullName "$dir\files"
        foreach($f in Get-ChildItem "$dir\files" -File){Scan "$Release $($f.Name)" $f.FullName}
    }
}
if($failed){throw 'Defender flagged this build.'}
$global:LASTEXITCODE=0
