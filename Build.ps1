param([Parameter(Mandatory)][string]$GameDir,[Parameter(Mandatory)][string]$FlagrumDir,[Parameter(Mandatory)][string]$WriterPath)
$ErrorActionPreference='Stop'
$GameDir=(Resolve-Path $GameDir).Path
$FlagrumDir=(Resolve-Path $FlagrumDir).Path
$WriterPath=(Resolve-Path $WriterPath).Path
Set-Location $PSScriptRoot
New-Item -ItemType Directory -Force work,dist | Out-Null
./src/Graph.ps1 $GameDir $FlagrumDir $WriterPath
./src/Package.ps1 $FlagrumDir
