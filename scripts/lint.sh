#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# Runs clang-tidy and cppcheck on the program sources.
# Usage: lint.sh BUILD_DIR [FILE...]
set -euo pipefail
build=$(cd "${1:?usage: lint.sh BUILD_DIR [FILE...]}" && pwd); shift
cd "$(dirname "$0")/.."
[[ -f $build/compile_commands.json ]] || { echo "lint: $build has no compile_commands.json" >&2; exit 1; }
if (($#)); then files=("$@"); else mapfile -t files < <(find src -name '*.cpp' | sort); fi
jobs=${JOBS:-$(nproc)}
status=0
tidy=$(command -v clang-tidy || command -v clang-tidy-14 || true)
if [[ -n $tidy ]]; then
    # GCC-only warning options are not an error for clang.
    options=(--extra-arg=-Wno-unknown-warning-option)
    # clang prefers the newest GCC directory, even one without C++ headers. Name the
    # directories of the compiler that builds the program instead.
    options+=(--extra-arg=-nostdinc++)
    while read -r directory; do
        options+=("--extra-arg=-cxx-isystem$directory")
    done < <("${CXX:-g++}" -E -v -x c++ /dev/null 2>&1 | sed -n '/^#include </,/^End/p' | grep 'c++')
    printf '%s\0' "${files[@]}" | xargs -0 -n 1 -P "$jobs" \
        "$tidy" --quiet -p "$build" "${options[@]}" 2> >(grep -vE 'warnings? generated|^$' >&2) || status=1
else
    echo "lint: clang-tidy is not installed; skipped" >&2
fi
# passedByValue: old versions of cppcheck do not know that std::string_view is cheap to copy.
if command -v cppcheck >/dev/null; then
    cppcheck --quiet -j "$jobs" --std=c++20 --language=c++ --enable=warning,performance,portability \
        --inline-suppr --suppress=missingIncludeSystem --suppress=passedByValue --error-exitcode=1 -I src "${files[@]}" || status=1
else
    echo "lint: cppcheck is not installed; skipped" >&2
fi
exit $status
