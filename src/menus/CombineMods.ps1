# Puts two built .fmod files into one that keeps the first one's ID, name and picture, so players install a single mod.
# Nothing is rebuilt: every packed file is copied as it is. Stops if both mods change the same archive.
param([Parameter(Mandatory)]$Main,[Parameter(Mandatory)]$Extra,[Parameter(Mandatory)]$FlagrumDir,$OutFile="$PSScriptRoot\out\dist\LucisTogether-with-menus.fmod")
$ErrorActionPreference='Stop'
$Main=(Resolve-Path $Main).Path; $Extra=(Resolve-Path $Extra).Path
New-Item -ItemType Directory -Force (Split-Path $OutFile) | Out-Null; $OutFile=Join-Path (Resolve-Path (Split-Path $OutFile)).Path (Split-Path $OutFile -Leaf)
if($OutFile -in $Main,$Extra){throw 'The output would overwrite an input'}
Get-ChildItem $FlagrumDir -Filter '*.dll' | Where-Object Name -match '^(Flagrum\.(Abstractions|Core)|Ionic|CommunityToolkit|K4os|Zstd|MemoryPack|Serilog|SixLabors)' | ForEach-Object {[void][Reflection.Assembly]::LoadFrom($_.FullName)}
[void][Reflection.Assembly]::LoadFrom("$FlagrumDir\Flagrum.Application.dll")
$mm='Flagrum.Application.Features.ModManager'
$providers=[MemoryPack.MemoryPackFormatterProvider]
$providers::Register[Flagrum.Abstractions.ModManager.Project.IFlagrumProjectArchive]((New-Object "$mm.Project.FlagrumProjectArchive+Formatter"))
$providers::Register[Flagrum.Abstractions.ModManager.Instructions.IModBuildInstruction]((New-Object "$mm.Instructions.Abstractions.ModBuildInstructionFormatter"))
$providers::Register[Flagrum.Abstractions.ModManager.Instructions.IPackedBuildInstruction]((New-Object "$mm.Instructions.Abstractions.PackedBuildInstructionFormatter"))
Add-Type -CompilerOptions '/nowarn:1701' -ReferencedAssemblies "$FlagrumDir\Flagrum.Abstractions.dll" -TypeDefinition 'using Flagrum.Abstractions.ModManager.Instructions;
public class ReadOnlyFactory:IModBuildInstructionFactory{
public T Create<T>() where T:IModBuildInstruction {throw new System.NotSupportedException();}
public void Inject(IModBuildInstruction item){}
}'
$temp=Join-Path ([IO.Path]::GetTempPath()) "lt-combine-$([guid]::NewGuid())"; New-Item -ItemType Directory $temp | Out-Null
# Each packed file as stored, and as the game reads it.
function Read-Mod($path,$tag){
  $pack=New-Object "$mm.Mod.FlagrumModPack" $path
  try{
    $pack.Read($path,[ReadOnlyFactory]::new()); if($pack.Mods.Count -ne 1){throw "Expected one mod in $path"}
    $m=$pack.Mods[0]; $files=[ordered]@{}; $n=0
    foreach($a in $m.Metadata.Archives){ foreach($i in $a.Instructions){
      $key="$($a.RelativePath)|$($a.Type)|$($a.Flags)|$($i.GetType().Name)|$($i.Uri)|$($i.Flags)"; if($files.Contains($key)){throw "Listed twice: $key"}
      $files[$key]=@{instruction=$i;file=$null;data=$null}
      if($m.FileTable.ContainsKey($i)){ $f="$temp\$tag-$n.ffg"; $n++; $m.Unpack($i,$f); $v=New-Object "$mm.Mod.FmodFragment"; $v.Read($f); $files[$key].file=$f; $files[$key].stored=(Get-FileHash $f).Hash; $files[$key].data=[Convert]::ToHexString([Security.Cryptography.SHA256]::HashData([byte[]]$v.GetReadableData())) }
    } }
    if($n -ne $m.FileTable.Count -or $m.Metadata.Instructions.Count){throw "Unsupported content in $path"}
    $m.UnpackThumbnail($path,"$temp\$tag.img"); @{mod=$m;files=$files;picture="$temp\$tag.img"}
  }finally{$pack.Dispose()}
}
try{
  $a=Read-Mod $Main main; $b=Read-Mod $Extra extra
  $both=@($a.mod.Metadata.Archives.RelativePath|Where-Object{$_ -in $b.mod.Metadata.Archives.RelativePath}); if($both){throw "Both mods change $($both -join ', ')"}
  foreach($f in @($a.files.Values)+@($b.files.Values)){ if($f.file){ $f.instruction.FilePath=Split-Path $f.file -Leaf; $f.instruction.DataSource=$f.file } }
  $meta=$a.mod.Metadata; foreach($x in $b.mod.Metadata.Archives){$meta.Archives.Add($x)}
  $fm=New-Object "$mm.Mod.FlagrumMod"; $fm.Metadata=$meta; $fm.ThumbnailPath=$a.picture
  $pack=New-Object "$mm.Mod.FlagrumModPack"; $pack.Mods.Add($fm); try{$pack.Write($OutFile)}finally{$pack.Dispose()}
  $c=Read-Mod $OutFile check; $want=@($a.files.Keys)+@($b.files.Keys)
  if(Compare-Object $want @($c.files.Keys)){throw 'The list of changes differs from the inputs'}
  foreach($k in $want){ $src=if($a.files.Contains($k)){$a.files[$k]}else{$b.files[$k]}; if($src.data -ne $c.files[$k].data){throw "Content differs: $k"}; "PASS $k $(if($src.data){"content SHA-256 $($src.data)"}else{'(reference, no file)'})$(if($src.stored -and $src.stored -ne $c.files[$k].stored){' [repacked]'})" }
  foreach($p in 'Guid','Name','Author','Description','Readme','Flags'){ if("$($c.mod.Metadata.$p)" -cne "$($meta.$p)"){throw "$p differs"} }
  if((Get-FileHash $a.picture).Hash -ne (Get-FileHash $c.picture).Hash){'Note: the picture was stored again in another form'}
  "$($c.mod.Metadata.Name)  $($c.mod.Metadata.Guid)`n$OutFile  $((Get-Item $OutFile).Length) bytes  SHA-256 $((Get-FileHash $OutFile).Hash)"
}finally{ Remove-Item $temp -Recurse -Force }
