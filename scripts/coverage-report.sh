#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# Writes an HTML coverage report from the counters of a finished test run.
# Usage: coverage-report.sh BUILD_DIR
set -euo pipefail
build=$(cd "${1:?usage: coverage-report.sh BUILD_DIR}" && pwd)
root=$(cd "$(dirname "$0")/.." && pwd)
command -v lcov >/dev/null || { echo "coverage: lcov is not installed" >&2; exit 1; }
raw=$build/coverage.raw report=$build/report
lcov --quiet --capture --directory "$build/src" --base-directory "$root" --output-file "$raw" \
    --rc lcov_branch_coverage=0 2> >(grep -v 'WARNING' >&2)
# Only the program: no system headers, generated files, or tests.
lcov --quiet --extract "$raw" "$root/src/*" --output-file "$build/coverage.info"
genhtml --quiet --title "Linux Capture Studio" --prefix "$root" --output-directory "$report" "$build/coverage.info"
lcov --summary "$build/coverage.info" 2>&1 | grep -E 'lines|functions'
echo "coverage: $report/index.html"
