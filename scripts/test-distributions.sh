#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
#
# Builds the project and runs its unit tests inside containers, starting from bare
# distribution images: this exercises install-deps.sh for real.
#
# Usage: test-distributions.sh IMAGE...   (e.g. debian:13 fedora:43)
# Logs: build/distributions/IMAGE.log. The images must be present or pullable.
set -uo pipefail
cd "$(dirname "$0")/.." || exit 1
engine=${ENGINE:-$(command -v docker || command -v podman)}
logs=${LOG_DIR:-build/distributions}
cpus=${CPUS:-5}
mkdir -p "$logs"

run_one() {
    local image=$1 log=$logs/${1//[:\/]/_}.log start=$SECONDS status
    # The sources travel through a pipe: bind mounts fail on network file systems.
    tar -c --exclude=./build --exclude=./.git --exclude=./docs/pdf --exclude=./docs/images --exclude=./dist --exclude=./.cache --exclude='.fuse_hidden*' . |
        "$engine" run --rm -i --cpus "$cpus" "$image" sh -c '
            set -e
            export QT_QPA_PLATFORM=offscreen
            { command -v tar && command -v bash; } >/dev/null 2>&1 || { zypper -n install tar gzip bash || apk add tar bash; }
            mkdir /src && cd /src && tar x
            scripts/install-deps.sh --yes --groups build,test
            scripts/install-deps.sh --check --groups build
            cmake -G Ninja -S . -B /build -DLCS_WARNINGS_AS_ERRORS=OFF
            cmake --build /build
            command -v ldconfig >/dev/null && ldconfig || true
            bash -c "time /build/src/linux-capture-studio --version"
            /build/tests/lcs-unit-tests --gtest_brief=1
            /build/tests/lcs-gui-tests --gtest_brief=1
            if command -v ffprobe >/dev/null; then
                /build/tests/lcs-media-tests --gtest_brief=1 >/tmp/media.log 2>&1 || { cat /tmp/media.log; exit 1; }
                grep -E "SKIPPED|PASSED|selected encoder" /tmp/media.log
            fi' >"$log" 2>&1
    status=$?
    printf '%-28s %s  %4ds  %s\n' "$image" "$( ((status == 0)) && echo PASS || echo "FAIL($status)")" \
        $((SECONDS - start)) "$(grep -oE '\[  PASSED  \].*|deps: this release.*' "$log" | tr '\n' ' ')"
    return $status
}

failures=0 pids=()
for image in "$@"; do run_one "$image" & pids+=($!); done
for pid in "${pids[@]}"; do wait "$pid" || failures=$((failures + 1)); done
exit $((failures > 0))
