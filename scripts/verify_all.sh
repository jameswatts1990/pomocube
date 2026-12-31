#!/usr/bin/env bash
# The nine checks in CLAUDE.md's Verification section, in one command.
#
# Every check runs even after one fails, so a contributor sees the whole
# picture in a single pass rather than fixing one failure only to meet the
# next. The exit status is non-zero if any check failed.
#
# This does not compile the firmware: that needs Arduino CLI with the pinned
# core and libraries, exactly as in .github/workflows/verify.yml, and it is
# still required before a change is called done.

set -u
cd "$(dirname "$0")/.."

PYTHON="${PYTHON:-}"
if [ -z "$PYTHON" ]; then
  if command -v python3 >/dev/null 2>&1; then PYTHON=python3; else PYTHON=python; fi
fi
CXX="${CXX:-}"
if [ -z "$CXX" ]; then
  if command -v g++ >/dev/null 2>&1; then CXX=g++; elif command -v clang++ >/dev/null 2>&1; then CXX=clang++; fi
fi

passed=()
failed=()

run() {
  local name="$1"
  shift
  echo
  echo "== $name"
  if "$@"; then
    passed+=("$name")
  else
    failed+=("$name")
  fi
}

core_tests() {
  if [ -z "$CXX" ]; then
    echo "No host C++ compiler found (g++ or clang++). Set CXX to point at one."
    return 1
  fi
  local dir
  dir="$(mktemp -d)"
  # Both host suites, as run-tests.ps1 and CI run them: the history-amendment
  # test is the one that proves exclude, trim and note survive an import.
  "$CXX" -std=c++17 -Wall -Wextra -Werror tests/core_logic_test.cpp tests/core_logic/*.cpp -o "$dir/core_logic_test" &&
    "$dir/core_logic_test" &&
    "$CXX" -std=c++17 -Wall -Wextra -Werror tests/history_amendment_test.cpp -o "$dir/history_amendment_test" &&
    "$dir/history_amendment_test"
}

# CLAUDE.md names the 24 pt header; CI checks every generated face, and so
# does this, because a mis-packed 9 pt header is as silent as a 24 pt one.
fonts() {
  local header ok=0
  for header in ESP32_S3_Pomodoro/FontNunito*.h; do
    local log
    log="$("$PYTHON" scripts/verify_gfxfont.py "$header" "")" || ok=1
    echo "$log"
    echo "$log" | grep -q "^  OK:" || ok=1
  done
  return $ok
}

run "Host core-logic tests" core_tests
run "Release metadata" "$PYTHON" tests/release_metadata_test.py
run "Circular layout" "$PYTHON" scripts/check_layout.py
run "Every screen drawn" "$PYTHON" tests/glass_render_test.py
run "Both appearances" "$PYTHON" scripts/check_theme.py
run "Web shell" "$PYTHON" scripts/check_web_shell.py
run "Spacing and type scale" "$PYTHON" scripts/check_tokens.py
run "Partition table" "$PYTHON" scripts/check_partitions.py
run "Generated font headers" fonts
run "Generated mark art" "$PYTHON" scripts/verify_markart.py

echo
echo "== Summary"
for name in "${passed[@]+"${passed[@]}"}"; do echo "  pass  $name"; done
for name in "${failed[@]+"${failed[@]}"}"; do echo "  FAIL  $name"; done
echo
echo "The firmware compile is not part of this script. Run it with Arduino CLI"
echo "as in .github/workflows/verify.yml before calling a change done."
[ "${#failed[@]}" -eq 0 ]
