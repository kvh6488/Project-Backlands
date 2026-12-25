#!/usr/bin/env bash
# ==============================================================================
# run_scenarios.sh - every headless scenario, twice, and the two must agree
# ==============================================================================
# The harness promises that one scenario run twice writes byte-identical files.
# Running everything twice and diffing tests that promise and catches what the
# unit tests cannot: a crash while drawing, a draw order that depends on a
# pointer, a roll taken from the clock instead of from a seeded stream.
#
#   tools/run_scenarios.sh <build dir> [output dir]
#
# Runs JOBS scenarios at a time (default 4). Needs a display; CI wraps it in
# xvfb-run.
# ==============================================================================
set -u
cd "$1" || exit 2
export OUT=${2:-../artifacts/check}
rm -rf "$OUT/a" "$OUT/b"
mkdir -p "$OUT"

check() {
  name=$(basename "$1" .txt)
  for pass in a b; do
    log="$OUT/$name.$pass.log"
    if ! ./Backlands --headless "$1" --out "$OUT/$pass/$name" >"$log" 2>&1; then
      echo "FAIL $name (run $pass)"
      tail -40 "$log"
      return 1
    fi
  done
  if ! diff -rq "$OUT/a/$name" "$OUT/b/$name"; then
    echo "FAIL $name: two runs differ"
    return 1
  fi
  echo "ok   $name"
}
export -f check

# xargs exits non-zero if any check did.
printf '%s\0' ../scenarios/*.txt | xargs -0 -P "${JOBS:-4}" -I{} bash -c 'check "$1"' _ {}
