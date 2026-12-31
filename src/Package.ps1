param($FlagrumDir)
$ErrorActionPreference='Stop'
Set-Location (Split-Path $PSScriptRoot)
$lib=$FlagrumDir; Get-ChildItem $lib -Filter '*.dll' | Where-Object Name -match '^(Flagrum\.(Abstractions|Core)|Ionic|CommunityToolkit|K4os|Zstd|MemoryPack|Serilog|SixLabors)' | ForEach-Object {[Reflection.Assembly]::LoadFrom($_.FullName) | Out-Null}; [void][Reflection.Assembly]::LoadFrom("$lib/Flagrum.Application.dll"); $mm='Flagrum.Application.Features.ModManager'; 
[MemoryPack.MemoryPackFormatterProvider]::Register[Flagrum.Abstractions.ModManager.Project.IFlagrumProjectArchive]((New-Object "$mm.Project.FlagrumProjectArchive+Formatter"))
[MemoryPack.MemoryPackFormatterProvider]::Register[Flagrum.Abstractions.ModManager.Instructions.IModBuildInstruction]((New-Object "$mm.Instructions.Abstractions.ModBuildInstructionFormatter"))
[MemoryPack.MemoryPackFormatterProvider]::Register[Flagrum.Abstractions.ModManager.Instructions.IPackedBuildInstruction]((New-Object "$mm.Instructions.Abstractions.PackedBuildInstructionFormatter"))
$uri='data://level/world/worldshare/worldshare_buddy.ebex'
$a=[Flagrum.Core.Archive.EbonyArchive]::new("$pwd/work/native-test.earc")
try{
$file=$a[$uri]
$bytes=$file.GetReadableData()
$processed=$null
$fragment=New-Object "$mm.Mod.FmodFragment"
$fragment.Data=[Flagrum.Core.Archive.EbonyArchiveFile]::GetProcessedData($uri,$file.Flags,$bytes,0,$true,[ref]$processed)
$fragment.OriginalSize=$bytes.Length
$fragment.ProcessedSize=$fragment.Data.Length
$fragment.Flags=$processed.Flags
$fragment.Key=$processed.Key
$fragment.RelativePath=$processed.RelativePath
$fragment.Write("$pwd/work/native.ffg")
$instruction=New-Object "$mm.Instructions.ReplacePackedFileBuildInstruction"
$instruction.Uri=$uri
$instruction.Flags=$file.Flags
$instruction.FilePath='native.ffg'
$instruction.DataSource="$pwd/work/native.ffg"
$archive=New-Object "$mm.Project.FlagrumProjectArchive"
$archive.RelativePath='level\world\worldshare\worldshare_buddy.earc'
$archive.Type='Change'
$archive.Flags=$a.Header.Flags
$archive.Instructions.Add($instruction)
# The shared fight's enemy (src/Combat.ps1). Listing its package here, as this archive
# does for its own on-demand characters, lets the script load it when a fight starts.
$enemy=New-Object "$mm.Instructions.AddReferenceBuildInstruction"
$enemy.Uri='data://character/es/es00/entry/es00_000_1sword.ebex@'
$enemy.Flags=[Flagrum.Abstractions.Archive.EbonyArchiveFileFlags]::Reference
$archive.Instructions.Add($enemy)
}finally{$a.Dispose()}
$meta=New-Object "$mm.Mod.FlagrumModMetadata"
$meta.Guid='29ae83bf-9b10-4440-b90f-58319aaab051'
$meta.Name="Lucis Together - Co-op 2.0"
$meta.Author='Lucis Together'
$meta.Description='Needs the matching dinput8.dll on each PC. Requires Steam build 6575095. Enable before launch.'
$meta.Readme='Use a spare on-foot free roam save with the full party outside battle, on open level ground. Use matching areas on both PCs. Press F10 for the co-op menu. Avoid quests and saving. Quit and disable the mod before regular play.'
$meta.Archives=@($archive)
$meta.Instructions=@()
$mod=New-Object "$mm.Mod.FlagrumMod"
$mod.Metadata=$meta
$mod.ThumbnailPath="$pwd/work/native-thumb.png"
if($IsWindows){
$img=[Drawing.Bitmap]::new(600,340)
$canvas=[Drawing.Graphics]::FromImage($img)
$canvas.Clear([Drawing.Color]::FromArgb(14,25,43))
$canvas.TextRenderingHint='AntiAliasGridFit'
$canvas.DrawString('LUCIS',[Drawing.Font]::new('Georgia',54),[Drawing.Brushes]::White,38,57)
$canvas.DrawString('TOGETHER',[Drawing.Font]::new('Georgia',54),[Drawing.Brushes]::White,38,135)
$canvas.DrawString("CO-OP   /   2.0",[Drawing.Font]::new('Segoe UI',17),[Drawing.Brushes]::Turquoise,48,253)
$img.Save($mod.ThumbnailPath,[Drawing.Imaging.ImageFormat]::Png)
$canvas.Dispose();$img.Dispose()
}else{ # System.Drawing is Windows only
  $draw='-size','600x340','xc:#0e192b','-fill','white','-pointsize','64','-draw',"text 40,115 'LUCIS'",'-draw',"text 40,195 'TOGETHER'",'-fill','turquoise','-pointsize','22','-draw',"text 48,275 'CO-OP   /   2.0'",$mod.ThumbnailPath
  & convert @draw
  if($LASTEXITCODE){throw 'ImageMagick could not draw the thumbnail'}
}
$pack=New-Object "$mm.Mod.FlagrumModPack"
$pack.Mods.Add($mod)
$path="$pwd/dist/LucisTogether-2.0.fmod"
$pack.Write($path)
Add-Type -CompilerOptions "/nowarn:1701" -ReferencedAssemblies "$lib/Flagrum.Abstractions.dll" -TypeDefinition 'using Flagrum.Abstractions.ModManager.Instructions;
public class ReadOnlyFactory:IModBuildInstructionFactory{
public T Create<T>() where T:IModBuildInstruction {throw new System.NotSupportedException();}
public void Inject(IModBuildInstruction item){}
}'
$test=[Flagrum.Application.Features.ModManager.Mod.FlagrumModPack]::new($path)
try{
$test.Read($path,[ReadOnlyFactory]::new())
$m=$test.Mods[0]
$i=$m.Metadata.Archives[0].Instructions[0]
$e=$m.Metadata.Archives[0].Instructions[1]
if($m.Metadata.Guid -ne $meta.Guid -or $m.Metadata.Archives[0].RelativePath -ne $archive.RelativePath -or $i.Uri -ne $uri -or $m.FileTable.Count -ne 1 -or $e.GetType().Name -ne 'AddReferenceBuildInstruction' -or $e.Uri -ne $enemy.Uri -or $e.Flags -ne $enemy.Flags){throw 'Metadata mismatch'}
$m.Unpack($i,"$pwd/work/check-native.ffg")
$verify=New-Object "Flagrum.Application.Features.ModManager.Mod.FmodFragment"
$verify.Read("$pwd/work/check-native.ffg")
if(![Linq.Enumerable]::SequenceEqual[byte]($bytes,$verify.GetReadableData())){throw 'Payload mismatch'}
"PASS Flagrum FMOD v$($test.Version) readback, one archive, one verified script, one enemy package"
}finally{$test.Dispose()}

$build=[ordered]@{
  Version=$meta.Name.Split(' ')[-1]
  Script=[Convert]::ToHexString([Security.Cryptography.SHA256]::HashData($bytes))
  Fragment=(Get-FileHash "$pwd/work/check-native.ffg").Hash
}
$build | ConvertTo-Json | Set-Content work/NativeBuild.json
