param([Parameter(Mandatory)][string]$GameDir,[Parameter(Mandatory)][string]$FlagrumDir,[Parameter(Mandatory)][string]$WriterPath)
$ErrorActionPreference='Stop'
$GameDir=(Resolve-Path $GameDir).Path
$FlagrumDir=(Resolve-Path $FlagrumDir).Path
$WriterPath=(Resolve-Path $WriterPath).Path
Set-Location $PSScriptRoot
./BuildUI.ps1
./src/Graph.ps1 $GameDir $FlagrumDir $WriterPath
./src/Package.ps1 $FlagrumDir
# The app is 1.9.2. It uses the unchanged 1.9.1 game mod.
$files=@('dist/LucisTogether.exe','dist/LucisTogether-1.9.1.fmod','README.md')
Compress-Archive -LiteralPath $files -DestinationPath dist/LucisTogether-1.9.2.zip -Force
$zip=[IO.Compression.ZipFile]::OpenRead("$PSScriptRoot/dist/LucisTogether-1.9.2.zip")
try{
  if($zip.Entries.Count -ne 3){throw 'Unexpected release contents'}
  foreach($name in $files){
    $entry=$zip.GetEntry((Split-Path $name -Leaf))
    $stream=$entry.Open()
    try{
      if((Get-FileHash -InputStream $stream).Hash -ne (Get-FileHash $name).Hash){throw "Bad file $name"}
    }finally{$stream.Dispose()}
  }
}finally{$zip.Dispose()}
'PASS player ZIP readback'
