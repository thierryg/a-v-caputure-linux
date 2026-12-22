#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# Starts WirePlumber with a private copy of its configuration and without hardware monitors:
# a test session must never open or reconfigure the sound cards and cameras of the machine.
# Exit code 77 = not installed. Called inside private-session.sh.
set -euo pipefail
command -v wireplumber >/dev/null || { echo "SKIP: wireplumber is not installed" >&2; exit 77; }
settings=
for directory in "${LCS_SYSROOT:-}/usr/share/wireplumber" /usr/share/wireplumber; do
    if [[ -d $directory ]]; then settings=$directory; break; fi
done
[[ -n $settings ]] || { echo "SKIP: the WirePlumber configuration was not found" >&2; exit 77; }
private=$XDG_RUNTIME_DIR/wireplumber
cp -r "$settings" "$private"
if [[ -d $private/main.lua.d ]]; then # Version 0.4
    rm -rf "$private/bluetooth.lua.d"
    sed -i -E '/^(alsa|v4l2|libcamera)_monitor\.enable/d' "$private/main.lua.d/90-enable-all.lua"
    sed -i -E '/bluetooth/d' "$private/wireplumber.conf"
else
    mkdir -p "$private/wireplumber.conf.d"
    echo 'wireplumber.profiles = { main = { hardware.audio = disabled, hardware.bluetooth = disabled, hardware.video-capture = disabled } }' \
        >"$private/wireplumber.conf.d/90-no-hardware.conf"
fi
export WIREPLUMBER_CONFIG_DIR=$private WIREPLUMBER_DATA_DIR=$settings
if [[ $settings == "${LCS_SYSROOT:-/nonexistent}"/* ]]; then
    libdir=$(echo "$LCS_SYSROOT"/usr/lib/*-linux-gnu)
    WIREPLUMBER_MODULE_DIR=$(echo "$libdir"/wireplumber-*)
    export WIREPLUMBER_MODULE_DIR LD_LIBRARY_PATH=$libdir
fi
exec wireplumber
