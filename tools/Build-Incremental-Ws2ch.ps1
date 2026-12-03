[CmdletBinding()]
param(
  [string]$ProjectPath = 'E:\tesla-fsd\t2can-waveshare-2ch',
  [string]$Stage = 'E:\tesla-fsd\t2can-waveshare-2ch\build_variants\20261203-110642-ws2ch-0f0b77a5\zh-CN\work\T2CAN-Universal-v3.30.3-LP_YL',
  [string]$BuildPath = 'E:\tesla-fsd\t2can-waveshare-2ch\build_variants\20261203-110642-ws2ch-0f0b77a5\zh-CN\build',
  [string]$ArduinoCli = 'E:\tesla-fsd\toolchain\arduino-cli.exe'
)

$ErrorActionPreference = 'Stop'
$env:ARDUINO_DIRECTORIES_DATA = 'E:\tesla-fsd\toolchain\arduino15'
$env:ARDUINO_DIRECTORIES_USER = 'C:\Users\zeenw\Documents\Arduino'
$env:ARDUINO_DIRECTORIES_DOWNLOADS = 'E:\tesla-fsd\toolchain\staging\packages'

# Copy every source file that changed after the staged snapshot was taken.
# Regenerate index_html.h from the current root dashboard after syncing.
$copied = @()
Get-ChildItem -LiteralPath $ProjectPath -File | Where-Object {
  $_.Extension -in '.h', '.ino', '.cpp', '.c' -and $_.Name -ne 'index_html.h'
} | ForEach-Object {
  $dest = Join-Path $Stage $_.Name
  if (Test-Path $dest) {
    $a = (Get-FileHash $_.FullName -Algorithm SHA256).Hash
    $b = (Get-FileHash $dest -Algorithm SHA256).Hash
    if ($a -ne $b) {
      Copy-Item -LiteralPath $_.FullName -Destination $dest -Force
      $copied += $_.Name
    }
  } else {
    Copy-Item -LiteralPath $_.FullName -Destination $dest -Force
    $copied += $_.Name
  }
}
Write-Host ("Resynced: " + ($copied -join ', '))

Copy-Item -LiteralPath (Join-Path $ProjectPath 'dashboard_source.html') -Destination (Join-Path $Stage 'dashboard_source.html') -Force
& python (Join-Path $ProjectPath 'tools\build_dashboard.py') --source (Join-Path $Stage 'dashboard_source.html') --header (Join-Path $Stage 'index_html.h')
if ($LASTEXITCODE -ne 0) { throw 'dashboard build failed' }

$options = 'FlashSize=16M,PartitionScheme=app3M_fat9M_16MB,USBMode=hwcdc,CDCOnBoot=cdc,DFUOnBoot=default,MSCOnBoot=default,DebugLevel=none,EraseFlash=none,EventsCore=1,LoopCore=1,JTAGAdapter=default,UploadMode=default,PSRAM=opi'
$extra = '-DBOARD_WAVESHARE_S3_CAN_2CH -DHTTP_MAX_SEND_WAIT=1500 -DHTTP_MAX_CLOSE_WAIT=1500 -DHTTP_MAX_DATA_WAIT=4000'
$fqbn = "esp32:esp32:esp32s3:$options"
& $ArduinoCli compile --fqbn $fqbn --build-path $BuildPath --build-property "compiler.cpp.extra_flags=$extra" $Stage
if ($LASTEXITCODE -ne 0) { throw 'incremental compile failed' }

$art = $BuildPath
$firmware = $BuildPath
$final = Join-Path $ProjectPath 'Final-Build'
New-Item -ItemType Directory -Force -Path $final | Out-Null
Copy-Item (Join-Path $firmware 'T2CAN-Universal-v3.30.3-LP_YL.ino.bin') (Join-Path $final 'T2CAN-Universal-v3.30.3-LP_YL.ws2ch.zh-CN.OTA.bin') -Force
Copy-Item (Join-Path $firmware 'T2CAN-Universal-v3.30.3-LP_YL.ino.merged.bin') (Join-Path $final 'T2CAN-Universal-v3.30.3-LP_YL.ws2ch.zh-CN.FULLFLASH.merged.bin') -Force
Write-Host 'Final-Build updated' -ForegroundColor Green
