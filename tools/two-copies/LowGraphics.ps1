# Back up the FFXV save folder, then write light graphics settings. -Restore puts the old settings file back.
# Close every copy of FFXV first. Saves are copied for safety and are never changed or restored by this script.
param([string]$SaveRoot,[string]$BackupRoot,[switch]$Restore)
. "$PSScriptRoot\Common.ps1"
if(!$SaveRoot){$SaveRoot=Join-Path ([Environment]::GetFolderPath('MyDocuments')) 'My Games\FINAL FANTASY XV\Steam'}
if(!$BackupRoot){$BackupRoot=Join-Path ([Environment]::GetFolderPath('LocalApplicationData')) 'LucisTogether\two-copies-backup'}
if(@(Get-Games).Count){throw 'Close FFXV first. It rewrites its settings on exit.'}
$found=@(Get-ChildItem -LiteralPath $SaveRoot -Recurse -Filter GraphicsConfig.ini)
if(!$found.Count){throw "No GraphicsConfig.ini under $SaveRoot. Start the game once, then close it."}
foreach($file in $found){
  $id=$file.FullName.Substring((Resolve-Path -LiteralPath $SaveRoot).Path.Length).Trim('\').Split('\')[0]
  $first=Join-Path $BackupRoot "$id\GraphicsConfig.original.ini"
  if($Restore){
    if(!(Test-Path -LiteralPath $first)){Write-Warning "No saved settings for $id";continue}
    Copy-Item -LiteralPath $first -Destination $file.FullName -Force
    Remove-Item -LiteralPath $first
    "Restored graphics settings for $id";continue
  }
  $copy=Join-Path $BackupRoot "$id\saves-$(Get-Date -Format yyyyMMdd-HHmmss)"
  New-Item -ItemType Directory -Force $copy | Out-Null
  Copy-Item -Path (Join-Path $file.DirectoryName '*') -Destination $copy -Recurse
  $want=@(Get-ChildItem -LiteralPath $file.DirectoryName -Recurse -File).Count
  if(@(Get-ChildItem -LiteralPath $copy -Recurse -File).Count -ne $want){throw 'Save backup is incomplete. Nothing was changed.'}
  # Keep the oldest settings, so a second run does not save the light ones over them.
  if(!(Test-Path -LiteralPath $first)){Copy-Item -LiteralPath $file.FullName -Destination $first}
  $light=@{
    DisplayResolutionWH='1280x720';GraphicsPreset='1';MaxFramerate='30';RenderingResolutionRatio='50';ShowFPS='1'
    FullScreenModeOnStartup='0';HardwareFullScreenMode='0';VSync='0'
    NvidiaHairWorks='0';NvidiaShadowLibs='0';NvidiaTurf='0';NvidiaVXAO='0'
    AmbientOcclusion='0';Antialias='0';HighSpecAsset='0';LightingQuality='0';ModelLODScaling='100';MotionBlur='0'
    ScreenFilterDetail='0';ShadowResolution='100';TerrainTesselation='0';TextureAnisotropicFilter='1';TextureStreamingMemory='1000'
  }
  $lines=foreach($line in [IO.File]::ReadAllLines($file.FullName)){
    if($line -match '^(\w+)=' -and $light.ContainsKey($Matches[1])){"$($Matches[1])=$($light[$Matches[1]])"}else{$line}
  }
  [IO.File]::WriteAllLines($file.FullName,[string[]]$lines)
  "Light settings written for $id. Saves copied to $copy"
}
