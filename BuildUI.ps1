$ErrorActionPreference='Stop'
Set-Location $PSScriptRoot
New-Item -ItemType Directory -Force dist,work |Out-Null
$csc="$env:windir\Microsoft.NET\Framework64\v4.0.30319\csc.exe"
$files=(Get-ChildItem src -Filter *.cs).FullName
# Players get the app without the test code. The tests are a separate program.
& $csc /nologo /optimize+ /target:winexe /platform:x64 "/win32manifest:$pwd\src\app.manifest" "/out:$pwd\dist\LucisTogether.exe" $files
if($LASTEXITCODE){throw 'Compilation failed'}
$files+="$pwd\tests\Tests.cs"
& $csc /nologo /optimize+ /target:winexe /platform:x64 /main:Tests "/out:$pwd\work\LucisTogetherTests.exe" $files
if($LASTEXITCODE){throw 'Compilation failed'}
$t=Start-Process "$pwd/work/LucisTogetherTests.exe" -WindowStyle Hidden -Wait -PassThru
Get-Content work/Test.log
if($t.ExitCode){throw 'Offline test failed'}
