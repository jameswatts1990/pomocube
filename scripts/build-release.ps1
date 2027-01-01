param(
  [string]$ArduinoCli = "arduino-cli"
)

$ErrorActionPreference = "Stop"
$projectDir = Split-Path -Parent $PSScriptRoot
$sketchPath = Join-Path $projectDir "ESP32_S3_Pomodoro"
$buildPath = Join-Path $projectDir ".release-build"
$firmwareDir = Join-Path $projectDir "web\flash\firmware"
$appBinary = Join-Path $buildPath "ESP32_S3_Pomodoro.ino.bin"
$fqbn = "esp32:esp32:esp32s3:UploadSpeed=115200,USBMode=hwcdc,CDCOnBoot=default,CPUFreq=160,FlashMode=qio,FlashSize=16M,PartitionScheme=huge_app,PSRAM=enabled,DebugLevel=none"

New-Item -ItemType Directory -Force -Path $buildPath, $firmwareDir | Out-Null
& $ArduinoCli compile --fqbn $fqbn --build-path $buildPath $sketchPath
if ($LASTEXITCODE -ne 0) { throw "Arduino firmware build failed." }
if (-not (Test-Path -LiteralPath $appBinary)) {
  throw "Arduino CLI did not produce the expected app binary: $appBinary"
}

# The installer writes four parts at their own offsets, never the merged image:
# that one is padded to the whole flash and would erase settings and history on
# every update. The list matches web/flash/manifest.json.
$dataDir = (& $ArduinoCli config get directories.data).Trim()
$bootApp0 = Join-Path $dataDir "packages\esp32\hardware\esp32\3.3.11\tools\partitions\boot_app0.bin"
Copy-Item -LiteralPath (Join-Path $buildPath "ESP32_S3_Pomodoro.ino.bootloader.bin") -Destination (Join-Path $firmwareDir "bootloader.bin") -Force
Copy-Item -LiteralPath (Join-Path $buildPath "ESP32_S3_Pomodoro.ino.partitions.bin") -Destination (Join-Path $firmwareDir "partitions.bin") -Force
Copy-Item -LiteralPath $bootApp0 -Destination (Join-Path $firmwareDir "boot_app0.bin") -Force
Copy-Item -LiteralPath $appBinary -Destination (Join-Path $firmwareDir "PomoCube-esp32s3.bin") -Force
# Not served to the installer, but kept beside the parts: the symbols that turn
# the backtrace in a diagnostic report back into function names and lines.
Copy-Item -LiteralPath (Join-Path $buildPath "ESP32_S3_Pomodoro.ino.elf") -Destination (Join-Path $firmwareDir "PomoCube-esp32s3.elf") -Force
Write-Host "Browser-flash parts ready in $firmwareDir"


# The focus lock, packaged for Chrome and Edge and for Firefox from the one
# source, beside the installer as the web-flasher workflow publishes it.
$webDir = Join-Path $projectDir "web\flash"
& python (Join-Path $PSScriptRoot "build_focus_lock.py") $webDir
if ($LASTEXITCODE -ne 0) { throw "Packaging the focus lock failed." }

# The flashing code the page loads, checked against its pinned hash, as the
# web-flasher workflow puts it beside the published page.
& python (Join-Path $PSScriptRoot "fetch_esp_web_tools.py") $webDir
if ($LASTEXITCODE -ne 0) { throw "Fetching ESP Web Tools failed." }
