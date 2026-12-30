# Builds the player ZIP from this source and the unchanged game mod in the public 1.9.1 release.
# Needs no game files. Build.ps1 makes the game mod from scratch.
$ErrorActionPreference='Stop'
Set-Location $PSScriptRoot
./BuildUI.ps1
$mod='LucisTogether-1.9.1.fmod'
$old="$PSScriptRoot/work/LucisTogether-1.9.1.zip"
Invoke-WebRequest 'https://github.com/Heartlessnobody/Lucis-Together/releases/download/v1.9.1/LucisTogether-1.9.1.zip' -OutFile $old
if((Get-FileHash $old).Hash -ne '849606766A1819F954A3AF56D5F7C11C220CE803573831014D95D1F102A4A03F'){throw 'The 1.9.1 release has changed'}
Expand-Archive $old "$PSScriptRoot/work/old" -Force
Copy-Item "work/old/$mod" "dist/$mod" -Force
if((Get-FileHash "dist/$mod").Hash -ne '4F04B52B578F2C5295ABA0D0051BCA151ACD3001CA6930759720BF9114694B54'){throw 'Unexpected game mod'}
$zip='dist/LucisTogether-1.9.2.zip'
Compress-Archive -LiteralPath 'dist/LucisTogether.exe',"dist/$mod",'README.md' -DestinationPath $zip -Force
Get-FileHash $zip,'dist/LucisTogether.exe',"dist/$mod" | ForEach-Object {"$($_.Hash.ToLower())  $(Split-Path $_.Path -Leaf)"} | Tee-Object dist/SHA256SUMS.txt
