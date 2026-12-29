# The nine checks in CLAUDE.md's Verification section, in one command.
#
# Every check runs even after one fails, so a contributor sees the whole
# picture in a single pass rather than fixing one failure only to meet the
# next. The exit code is non-zero if any check failed.
#
# This does not compile the firmware: that needs Arduino CLI with the pinned
# core and libraries, exactly as in .github/workflows/verify.yml, and it is
# still required before a change is called done.

param(
  [string]$Python = ""
)

$ErrorActionPreference = "Continue"
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root

if (-not $Python) {
  $candidate = Get-Command python, python3, py -ErrorAction SilentlyContinue |
    Select-Object -First 1
  if (-not $candidate) { throw "Install Python 3 or pass -Python." }
  $Python = $candidate.Source
}

$results = [ordered]@{}

function Invoke-Check([string]$Name, [scriptblock]$Body) {
  Write-Host ""
  Write-Host "== $Name"
  try {
    & $Body
    $results[$Name] = ($LASTEXITCODE -eq 0)
  } catch {
    Write-Host $_.Exception.Message
    $results[$Name] = $false
  }
}

Invoke-Check "Host core-logic tests" {
  & (Join-Path $PSScriptRoot "..\tests\run-tests.ps1")
  $global:LASTEXITCODE = 0
}
Invoke-Check "Release metadata" { & $Python tests/release_metadata_test.py }
Invoke-Check "Circular layout" { & $Python scripts/check_layout.py }
Invoke-Check "Every screen drawn" { & $Python tests/glass_render_test.py }
Invoke-Check "Both appearances" { & $Python scripts/check_theme.py }
Invoke-Check "Web shell" { & $Python scripts/check_web_shell.py }
Invoke-Check "Spacing and type scale" { & $Python scripts/check_tokens.py }
Invoke-Check "Partition table" { & $Python scripts/check_partitions.py }
Invoke-Check "Generated mark art" { & $Python scripts/verify_markart.py }
# CLAUDE.md names the 24 pt header; CI checks every generated face, and so
# does this, because a mis-packed 9 pt header is as silent as a 24 pt one.
Invoke-Check "Generated font headers" {
  $bad = 0
  foreach ($header in Get-ChildItem "ESP32_S3_Pomodoro/FontNunito*.h") {
    $log = & $Python scripts/verify_gfxfont.py $header.FullName "" | Out-String
    Write-Host $log.TrimEnd()
    if ($LASTEXITCODE -ne 0 -or $log -notmatch "(?m)^  OK:") { $bad = 1 }
  }
  $global:LASTEXITCODE = $bad
}

Write-Host ""
Write-Host "== Summary"
foreach ($entry in $results.GetEnumerator()) {
  $mark = if ($entry.Value) { "  pass " } else { "  FAIL " }
  Write-Host "$mark $($entry.Key)"
}
Write-Host ""
Write-Host "The firmware compile is not part of this script. Run it with Arduino CLI"
Write-Host "as in .github/workflows/verify.yml before calling a change done."
if ($results.Values -contains $false) { exit 1 }
exit 0
