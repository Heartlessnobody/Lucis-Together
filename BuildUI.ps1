$ErrorActionPreference='Stop'
Set-Location $PSScriptRoot
New-Item -ItemType Directory -Force dist,work |Out-Null
$files=(Get-ChildItem src -Filter *.cs).FullName
& "$env:windir\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo /optimize+ /target:winexe /platform:x64 "/out:$pwd\dist\LucisTogether.exe" $files
if($LASTEXITCODE){throw 'Compilation failed'}
$t=Start-Process "$pwd/dist/LucisTogether.exe" -ArgumentList '--test' -WindowStyle Hidden -Wait -PassThru
Get-Content dist/Test.log
if($t.ExitCode){throw 'Offline test failed'}
