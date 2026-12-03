[CmdletBinding()]
param(
  [string]$ProjectPath = 'E:\tesla-fsd\t2can-waveshare-2ch',
  [string]$ArduinoCli = 'E:\tesla-fsd\toolchain\arduino-cli.exe',
  [string]$CacheBuild = 'E:\tesla-fsd\t2can-waveshare-2ch\build_variants\_cache_ws2ch'
)

$ErrorActionPreference = 'Stop'
$env:ARDUINO_DIRECTORIES_DATA = 'E:\tesla-fsd\toolchain\arduino15'
$env:ARDUINO_DIRECTORIES_USER = 'C:\Users\zeenw\Documents\Arduino'
$env:ARDUINO_DIRECTORIES_DOWNLOADS = 'E:\tesla-fsd\toolchain\staging\packages'

$sketch = Join-Path $ProjectPath 'T2CAN-Universal-v3.30.3-LP_YL.ino'
$stage = 'E:\tesla-fsd\t2can-waveshare-2ch\build_variants\_stage_ws2ch\T2CAN-Universal-v3.30.3-LP_YL'
New-Item -ItemType Directory -Force -Path $stage | Out-Null

# Sync the sketch sources into the staging copy (skip caches and outputs).
$skip = @('.git', 'build', 'build_variants', 'Final-Build', 'dist', 'web', 'flashing', '__pycache__', '.pio')
Get-ChildItem -LiteralPath $ProjectPath -Force | Where-Object { $skip -notcontains $_.Name } | ForEach-Object {
  $dest = Join-Path $stage $_.Name
  if ($_.PSIsContainer) {
    if (-not (Test-Path $dest)) {
      Copy-Item -LiteralPath $_.FullName -Destination $dest -Recurse -Force
    } else {
      Copy-Item -LiteralPath (Join-Path $_.FullName '*') -Destination $dest -Recurse -Force -ErrorAction SilentlyContinue
    }
  } else {
    Copy-Item -LiteralPath $_.FullName -Destination $dest -Force
  }
}

# Regenerate from the current Chinese source, even when the cache predates it.
& python (Join-Path $ProjectPath 'tools\build_dashboard.py') --source (Join-Path $stage 'dashboard_source.html') --header (Join-Path $stage 'index_html.h')
if ($LASTEXITCODE -ne 0) { throw "dashboard build failed" }

$options = 'FlashSize=16M,PartitionScheme=app3M_fat9M_16MB,USBMode=hwcdc,CDCOnBoot=cdc,DFUOnBoot=default,MSCOnBoot=default,DebugLevel=none,EraseFlash=none,EventsCore=1,LoopCore=1,JTAGAdapter=default,UploadMode=default,PSRAM=opi'
$extra = '-DBOARD_WAVESHARE_S3_CAN_2CH -DHTTP_MAX_SEND_WAIT=1500 -DHTTP_MAX_CLOSE_WAIT=1500 -DHTTP_MAX_DATA_WAIT=4000'
$fqbn = "esp32:esp32:esp32s3:$options"
New-Item -ItemType Directory -Force -Path $CacheBuild | Out-Null
& $ArduinoCli compile --fqbn $fqbn --build-path $CacheBuild --build-property "compiler.cpp.extra_flags=$extra" $stage
if ($LASTEXITCODE -ne 0) { throw "compile failed" }
Write-Host "OK: cached build at $CacheBuild" -ForegroundColor Green
