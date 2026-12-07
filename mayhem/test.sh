#!/usr/bin/env bash
#
# mayhem/test.sh — RUN this repo's OWN functional test suite (already built by mayhem/build.sh).
# exit 0 = pass. EDIT per repo. PATCH-grade oracle: after an agent patches the source, the grader
# rebuilds (build.sh) then runs this. DELETE this file if the repo has no meaningful tests.
#
# IMPORTANT:
#  * Must assert BEHAVIOR/OUTPUT, not just exit status. The oracle has to check asserted values /
#    golden-output diffs / known-answer results — so a PATCH that "fixes" a bug by making the program
#    exit(0) (or any no-op) FAILS here. Running inputs and checking only "exit 0 / didn't crash" is
#    NOT a functional test (it's trivially reward-hackable) — use the project's real assertion suite.
#  * Do NOT build here — mayhem/build.sh already compiled the test suite (with the project's normal
#    flags). This script only RUNS the pre-built tests and reports counts. If the test runner is
#    missing, that's a build.sh bug — fail loudly rather than silently rebuilding.
#  * REQUIRED OUTPUT — a CTRF (https://ctrf.io) summary so Mayhem/the PATCH grader reads the counts:
#      - writes a CTRF JSON report to ${CTRF_REPORT:-$SRC/ctrf-report.json}, and
#      - prints a one-line `CTRF {...}` marker to stdout (same JSON, compact).
#    Only `results.summary` (with tests/passed/failed/pending/skipped/other) is required.
#    Use the emit_ctrf helper below; it computes tests = passed+failed+skipped and sets the exit
#    code (0 iff failed==0). Map your framework's output to passed/failed/skipped.
set -uo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${MAYHEM_JOBS:=$(nproc)}"   # build parallelism; env-overridable, falls back to nproc (use -j"$MAYHEM_JOBS")
cd "$SRC"

# emit_ctrf <tool> <passed> <failed> [skipped] [pending] [other]
# Writes a CTRF report (file + stdout `CTRF {...}` marker) and returns non-zero iff failed>0.
emit_ctrf() {
  local tool="$1" passed="$2" failed="$3" skipped="${4:-0}" pending="${5:-0}" other="${6:-0}"
  local tests=$(( passed + failed + skipped + pending + other ))
  cat > "${CTRF_REPORT:-$SRC/ctrf-report.json}" <<JSON
{
  "results": {
    "tool": { "name": "$tool" },
    "summary": {
      "tests": $tests,
      "passed": $passed,
      "failed": $failed,
      "pending": $pending,
      "skipped": $skipped,
      "other": $other
    }
  }
}
JSON
  printf 'CTRF {"results":{"tool":{"name":"%s"},"summary":{"tests":%d,"passed":%d,"failed":%d,"pending":%d,"skipped":%d,"other":%d}}}\n' \
    "$tool" "$tests" "$passed" "$failed" "$pending" "$skipped" "$other"
  [ "$failed" -eq 0 ]
}

# RUN the upstream googletest suite (test/src, built by build.sh against the mock backend).
RUNNER="$SRC/build/mayhem-test/polyscope-test"
if [ ! -x "$RUNNER" ]; then
  echo "test.sh: $RUNNER missing (mayhem/build.sh builds it)" >&2
  emit_ctrf "googletest" 0 1 0
  exit 1
fi
# the suite writes screenshots/ini files into its cwd: run it in a scratch dir
WORK="$(mktemp -d "${TMPDIR:-/tmp}/polyscope-test.XXXXXX")"
LOG="$WORK/gtest.log"
( cd "$WORK" && "$RUNNER" --gtest_output="json:$WORK/gtest.json" ) >"$LOG" 2>&1
rc=$?
tail -n 15 "$LOG"
passed=0; failed=0; skipped=0
if [ -s "$WORK/gtest.json" ]; then
  total=$(grep -m1 -o '"tests": *[0-9]*' "$WORK/gtest.json" | grep -o '[0-9]*$')
  failed=$(grep -m1 -o '"failures": *[0-9]*' "$WORK/gtest.json" | grep -o '[0-9]*$')
  disabled=$(grep -m1 -o '"disabled": *[0-9]*' "$WORK/gtest.json" | grep -o '[0-9]*$')
  skipped=$(grep -c '"result": *"SKIPPED"' "$WORK/gtest.json" || true)
  passed=$(( total - failed - skipped ))
  : "${disabled:=0}"
fi
# a suite that produced no report, or exited non-zero with no recorded failure, is a failure
if [ ! -s "$WORK/gtest.json" ] || { [ "$rc" -ne 0 ] && [ "$failed" -eq 0 ]; }; then
  failed=$(( failed + 1 ))
fi
# upstream ships 199 tests; fewer means the suite did not actually run
if [ "$(( passed + failed + skipped ))" -lt 199 ]; then
  echo "test.sh: only $(( passed + failed + skipped )) tests reported (expected 199)" >&2
  failed=$(( failed + 1 ))
fi
rm -rf "$WORK"
emit_ctrf "googletest" "$passed" "$failed" "$skipped"
