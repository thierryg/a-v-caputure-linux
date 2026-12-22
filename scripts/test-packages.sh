#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
#
# Builds the native package in a container and then installs, starts, and removes it in a
# fresh container that has never seen the build tools.
#
# Usage: test-packages.sh BUILD_IMAGE[=INSTALL_IMAGE[,INSTALL_IMAGE...]]...
#   e.g. test-packages.sh fedora:44 ubuntu:24.04=ubuntu:24.04,linuxmintd/mint22-amd64
# Packages and logs: dist/containers/BUILD_IMAGE/ (or OUTPUT_DIR).
# REUSE=1 skips the build and tests the packages that are already there.
set -uo pipefail
cd "$(dirname "$0")/.." || exit 1
engine=${ENGINE:-$(command -v docker || command -v podman)}
output=${OUTPUT_DIR:-dist/containers}
cpus=${CPUS:-4}

run_one() {
    local build=${1%%=*} targets=${1#*=} start=$SECONDS directory log target failed=0
    directory=$output/${build//[:\/]/_}
    mkdir -p "$directory"
    log=$directory/build.log
    # Everything travels through pipes: bind mounts fail on network file systems.
    if [[ -z ${REUSE:-} ]] && ! tar -c --exclude=./build --exclude=./.git --exclude=./dist --exclude=./.cache --exclude='.fuse_hidden*' . |
        "$engine" run --rm -i --cpus "$cpus" "$build" sh -c '
            set -e
            exec 3>&1 >&2
            { command -v tar && command -v bash; } >/dev/null 2>&1 || zypper -n install tar gzip bash
            mkdir /src && cd /src && tar x
            scripts/install-deps.sh --yes --groups build,test,package
            DIST_DIR=/dist scripts/package.sh auto
            cd /dist
            rm -f ./*debuginfo* ./*debugsource* ./*dbgsym* ./*.tar.gz
            tar c . >&3' 2>"$log" | tar -x -C "$directory"; then
        printf '%-20s FAIL build (%s)\n' "$build" "$log"
        return 1
    fi
    for target in ${targets//,/ }; do
        log=$directory/install-${target//[:\/]/_}.log
        # shellcheck disable=SC2016
        if (cd "$directory" && find . -name "*.deb" -o -name "*.rpm" | tar -c -T -) |
            "$engine" run --rm -i --cpus "$cpus" "$target" sh -c '
                set -e
                export DEBIAN_FRONTEND=noninteractive QT_QPA_PLATFORM=offscreen
                command -v tar >/dev/null || { command -v zypper >/dev/null && zypper -n install tar || dnf -y install tar; }
                mkdir /p && cd /p && tar x && ls
                name=linux-capture-studio
                if command -v apt-get >/dev/null; then
                    apt-get update -q && apt-get install -yq ./*.deb
                    remove="apt-get purge -yq $name"
                elif command -v zypper >/dev/null; then
                    zypper -n install --allow-unsigned-rpm ./*.rpm
                    remove="zypper -n remove $name"
                else
                    if grep -qE "^ID=.?(almalinux|rocky|centos)" /etc/os-release; then
                        release=$(sed -nE "s/^VERSION_ID=.?([0-9]+).*/\1/p" /etc/os-release)
                        dnf -y install epel-release dnf-plugins-core && dnf config-manager --set-enabled crb
                        dnf -y install "https://mirrors.rpmfusion.org/free/el/rpmfusion-free-release-$release.noarch.rpm" || true
                    fi
                    dnf -y install ./*.rpm
                    remove="dnf -y remove $name"
                fi
                $name --version
                $name --diagnostics | grep -E "\| (h264|vp9|av1) .*usable"
                test -s /usr/share/applications/org.linuxcapture.Studio.desktop
                $remove
                test ! -e /usr/bin/$name
                test ! -e /usr/share/applications/org.linuxcapture.Studio.desktop
                test ! -e /usr/share/$name
                echo "REMOVED CLEANLY"' >"$log" 2>&1; then
            printf '%-20s PASS on %s: %s\n' "$build" "$target" "$(cd "$directory" && find . -name "*.deb" -o -name "*.rpm" | tr '\n' ' ')"
        else
            printf '%-20s FAIL on %s (%s)\n' "$build" "$target" "$log"
            failed=1
        fi
    done
    echo "$build: $((SECONDS - start)) s"
    return $failed
}

failures=0 pids=()
for spec in "$@"; do run_one "$spec" & pids+=($!); done
for pid in "${pids[@]}"; do wait "$pid" || failures=$((failures + 1)); done
exit $((failures > 0))
