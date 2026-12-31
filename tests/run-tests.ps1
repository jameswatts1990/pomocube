param(
  [string]$Compiler = ""
)

$ErrorActionPreference = "Stop"
$projectDir = Split-Path -Parent $PSScriptRoot
# main() and one file of tests per topic header of CoreLogic.h.
$sourcePaths = @(Join-Path $PSScriptRoot "core_logic_test.cpp") +
  (Get-ChildItem (Join-Path $PSScriptRoot "core_logic") -Filter *.cpp |
    Sort-Object Name | ForEach-Object { $_.FullName })
$outputPath = Join-Path $PSScriptRoot "core_logic_test.exe"

if (-not $Compiler) {
  $candidate = Get-Command g++, clang++ -ErrorAction SilentlyContinue |
    Select-Object -First 1
  if (-not $candidate) {
    throw "Install a host C++ compiler (g++ or clang++) or pass -Compiler. Firmware compilation still runs compile-time checks."
  }
  $Compiler = $candidate.Source
}

& $Compiler -std=c++17 -Wall -Wextra -Werror @sourcePaths -o $outputPath
if ($LASTEXITCODE -ne 0) { throw "Core logic test compilation failed." }
& $outputPath
if ($LASTEXITCODE -ne 0) { throw "Core logic tests failed." }
Write-Host "Core logic tests passed."

# History record version 5: amendments, import and export. CI adds the
# sanitisers; they are left off here because not every host toolchain has them.
$amendmentSource = Join-Path $PSScriptRoot "history_amendment_test.cpp"
$amendmentOutput = Join-Path $PSScriptRoot "history_amendment_test.exe"
& $Compiler -std=c++17 -Wall -Wextra -Werror $amendmentSource -o $amendmentOutput
if ($LASTEXITCODE -ne 0) { throw "History amendment test compilation failed." }
& $amendmentOutput
if ($LASTEXITCODE -ne 0) { throw "History amendment tests failed." }

