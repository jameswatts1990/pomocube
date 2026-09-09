param(
  [string]$ArduinoCli = "arduino-cli"
)

$ErrorActionPreference = "Stop"
$projectDir = Split-Path -Parent $PSScriptRoot
$sketchPath = Join-Path $projectDir "ESP32_S3_Pomodoro"
$buildPath = Join-Path $projectDir ".release-build"
$firmwareDir = Join-Path $projectDir "web\flash\firmware"
$mergedBinary = Join-Path $buildPath "ESP32_S3_Pomodoro.ino.merged.bin"
$releaseBinary = Join-Path $firmwareDir "PomoCube-esp32s3.bin"
$fqbn = "esp32:esp32:esp32s3:UploadSpeed=115200,USBMode=hwcdc,CDCOnBoot=default,CPUFreq=160,FlashMode=qio,FlashSize=16M,PartitionScheme=huge_app,PSRAM=enabled,DebugLevel=none"

New-Item -ItemType Directory -Force -Path $buildPath, $firmwareDir | Out-Null
& $ArduinoCli compile --fqbn $fqbn --build-path $buildPath $sketchPath
if ($LASTEXITCODE -ne 0) { throw "Arduino firmware build failed." }
if (-not (Test-Path -LiteralPath $mergedBinary)) {
  throw "Arduino CLI did not produce the expected merged binary: $mergedBinary"
}
Copy-Item -LiteralPath $mergedBinary -Destination $releaseBinary -Force
Write-Host "Browser-flash image ready: $releaseBinary"

