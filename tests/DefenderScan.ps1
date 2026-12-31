# Scans files with Microsoft Defender, first on demand and then as fresh downloads with real-time protection on.
# Reports only. It changes nothing in the files and adds no exclusions for them.
# Meant for a throwaway GitHub machine: it updates Defender and turns its protection on.
param([Parameter(Mandatory)][string[]]$Files)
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
foreach($f in $Files){Scan $f $f;if($last){$failed=$true}}
# Real-time protection judges downloads more strictly than a manual scan, so mark copies as downloaded and open them.
Set-MpPreference -DisableRealtimeMonitoring $false
for($i=0;$i -lt 12 -and !(Get-MpComputerStatus).RealTimeProtectionEnabled;$i++){Start-Sleep 5}
if((Get-MpComputerStatus).RealTimeProtectionEnabled){
    $dir="$env:RUNNER_TEMP\downloads";New-Item -ItemType Directory $dir |Out-Null
    foreach($f in $Files){
        $name=$f -replace '[\\/]','_'
        try{
            Copy-Item $f "$dir\$name"
            Set-Content "$dir\$name" -Stream Zone.Identifier -Value "[ZoneTransfer]`nZoneId=3"
            [void][IO.File]::ReadAllBytes("$dir\$name")
        }catch{"Blocked: $name $_"}
    }
    Start-Sleep 30
    foreach($f in $Files){$name=$f -replace '[\\/]','_';if(!(Test-Path "$dir\$name")){"REMOVED $name";$failed=$true}else{"Real-time protection left $name alone"}}
}else{'Real-time protection could not be turned on here, so that check was skipped.'}
$found=Get-MpThreatDetection | Where-Object {"$($_.Resources)" -notmatch 'eicar'}
if($found){$found | Format-List ThreatID,Resources,ProcessName;Get-MpThreat | Format-List ThreatName,ThreatID;$failed=$true}
if($failed){throw 'Defender flagged a file.'}
"PASS Defender found nothing in $($Files.Count) files"
$global:LASTEXITCODE=0
