param(
  [string]$Compiler = ""
)

$ErrorActionPreference = "Stop"
$projectDir = Split-Path -Parent $PSScriptRoot
$sourcePath = Join-Path $PSScriptRoot "core_logic_test.cpp"
$outputPath = Join-Path $PSScriptRoot "core_logic_test.exe"

if (-not $Compiler) {
  $candidate = Get-Command g++, clang++ -ErrorAction SilentlyContinue |
    Select-Object -First 1
  if (-not $candidate) {
    throw "Install a host C++ compiler (g++ or clang++) or pass -Compiler. Firmware compilation still runs compile-time checks."
  }
  $Compiler = $candidate.Source
}

& $Compiler -std=c++17 -Wall -Wextra -Werror $sourcePath -o $outputPath
if ($LASTEXITCODE -ne 0) { throw "Core logic test compilation failed." }
& $outputPath
if ($LASTEXITCODE -ne 0) { throw "Core logic tests failed." }
Write-Host "Core logic tests passed."

