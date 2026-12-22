#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# Runs a command in a throw-away graphical session. Nothing touches the caller's
# desktop: display, D-Bus, sound server, home, and runtime directory are private.
#
# Usage: private-session.sh x11|wayland|wayland-portal COMMAND [ARG...]
# Exit code 77 means that a required program is missing (tests report it as skipped).
set -euo pipefail

readonly SKIP=77
kind=${1:?usage: private-session.sh x11|wayland|wayland-portal COMMAND [ARG...]}
shift

# Programs from an unpacked sysroot (scripts/bootstrap-sysroot.sh) are found too.
if [[ -n ${LCS_SYSROOT:-} ]]; then
    libdir=$(echo "$LCS_SYSROOT"/usr/lib/*-linux-gnu)
    export PATH=$PATH:$LCS_SYSROOT/usr/bin
    export XDG_DATA_DIRS=$LCS_SYSROOT/usr/share:${XDG_DATA_DIRS:-/usr/local/share:/usr/share}
    export XDG_CONFIG_DIRS=$LCS_SYSROOT/etc/xdg:${XDG_CONFIG_DIRS:-/etc/xdg}
    export QT_PLUGIN_PATH=$libdir/qt6/plugins
    # Only for servers from the sysroot; the tested program has its own rpath.
    server_env=(env "LD_LIBRARY_PATH=$libdir:$libdir/pulseaudio")
else
    server_env=(env)
fi

need() {
    local program
    for program in "$@"; do
        command -v "$program" >/dev/null || { echo "SKIP: $program is not installed" >&2; exit $SKIP; }
    done
}

work=$(mktemp -d "${TMPDIR:-/tmp}/lcs-session.XXXXXX")
pids=()
cleanup() {
    local pid
    for pid in "${pids[@]}"; do kill "$pid" 2>/dev/null || true; done
    wait 2>/dev/null || true
    [[ -n ${LCS_KEEP_LOGS:-} ]] && cp "$work"/*.log "$LCS_KEEP_LOGS"/ 2>/dev/null || true
    # The document portal mounts a FUSE file system in the private runtime directory.
    fusermount -uz "$work/runtime/doc" 2>/dev/null || fusermount3 -uz "$work/runtime/doc" 2>/dev/null || true
    rm -rf --one-file-system "$work"
}
trap cleanup EXIT

# Runs a server in the background and records it for cleanup.
serve() {
    local name=$1
    shift
    "$@" >"$work/$name.log" 2>&1 &
    pids+=($!)
}
wait_for() { # DESCRIPTION COMMAND...
    local what=$1 i
    shift
    for ((i = 0; i < 100; i++)); do
        if "$@" >/dev/null 2>&1; then return 0; fi
        sleep 0.1
    done
    echo "private-session: timeout: $what" >&2
    tail -n 20 "$work"/*.log >&2
    exit 1
}

mkdir -p "$work"/{home,runtime,config,data,state,cache}
chmod 700 "$work/runtime"
export HOME=$work/home XDG_RUNTIME_DIR=$work/runtime XDG_CONFIG_HOME=$work/config
export XDG_DATA_HOME=$work/data XDG_STATE_HOME=$work/state XDG_CACHE_HOME=$work/cache
export GSETTINGS_BACKEND=keyfile NO_AT_BRIDGE=1
export LC_ALL=${LCS_TEST_LOCALE:-C.UTF-8}
unset DISPLAY WAYLAND_DISPLAY XAUTHORITY PULSE_SERVER XDG_CURRENT_DESKTOP DESKTOP_SESSION
unset DBUS_SESSION_BUS_ADDRESS SESSION_MANAGER QT_QPA_PLATFORMTHEME QT_STYLE_OVERRIDE GTK_MODULES

# The bus starts with the private environment, so that services it activates are private too.
need dbus-daemon
DBUS_SESSION_BUS_ADDRESS=unix:path=$XDG_RUNTIME_DIR/bus
export DBUS_SESSION_BUS_ADDRESS
serve dbus dbus-daemon --session --nofork --nopidfile --address="$DBUS_SESSION_BUS_ADDRESS"
wait_for "D-Bus" test -S "$XDG_RUNTIME_DIR/bus"

if command -v pulseaudio >/dev/null && [[ -z ${LCS_NO_AUDIO:-} ]]; then
    export PULSE_SERVER=unix:$XDG_RUNTIME_DIR/pulse-test
    serve pulse pulseaudio -n --daemonize=no --use-pid-file=no --exit-idle-time=-1 \
        --load="module-native-protocol-unix socket=$XDG_RUNTIME_DIR/pulse-test auth-anonymous=1" \
        --load="module-null-sink sink_name=speakers sink_properties=device.description=Speakers" \
        --load="module-null-sink sink_name=virtualmic" \
        --load="module-remap-source master=virtualmic.monitor source_name=microphone source_properties=device.description=Microphone" \
        --load="module-sine sink=speakers frequency=440"
fi

case $kind in
x11)
    need Xvfb openbox
    export XDG_SESSION_TYPE=x11 QT_QPA_PLATFORM=xcb
    exec 9<>"$work/display"
    serve xvfb "${server_env[@]}" Xvfb -displayfd 9 -screen 0 "${LCS_TEST_SCREEN:-1280x800x24}" -nolisten tcp 9>&9
    wait_for "X server" test -s "$work/display"
    DISPLAY=:$(tr -d '\n' <"$work/display")
    export DISPLAY
    serve openbox "${server_env[@]}" openbox
    wait_for "window manager" bash -c 'xprop -root _NET_SUPPORTING_WM_CHECK | grep -q "window id"'
    ;;
wayland | wayland-portal)
    need sway
    export XDG_SESSION_TYPE=wayland QT_QPA_PLATFORM=wayland XDG_CURRENT_DESKTOP=sway
    cat >"$work/sway.conf" <<CONF
xwayland disable
output HEADLESS-1 resolution 1280x720 position 0 0
output HEADLESS-2 resolution 800x600 position 1280 0
output HEADLESS-1 background #204080 solid_color
output HEADLESS-2 background #802040 solid_color
CONF
    serve sway "${server_env[@]}" WLR_BACKENDS=headless WLR_HEADLESS_OUTPUTS=2 WLR_RENDERER=pixman \
        WLR_LIBINPUT_NO_DEVICES=1 sway --unsupported-gpu -c "$work/sway.conf"
    find_socket() { compgen -G "$XDG_RUNTIME_DIR/wayland-*[0-9]"; }
    wait_for "compositor" find_socket
    WAYLAND_DISPLAY=$(basename "$(find_socket | head -1)")
    export WAYLAND_DISPLAY
    if [[ $kind == wayland-portal ]]; then
        need pipewire
        serve pipewire pipewire
        wait_for "PipeWire" test -S "$XDG_RUNTIME_DIR/pipewire-0"
        serve wireplumber "$(dirname "$0")/private-wireplumber.sh"
        # The real portal with the wlroots implementation, restricted to HEADLESS-1.
        frontend='' implementation='' description=''
        for directory in "${LCS_SYSROOT:-}"/usr/libexec /usr/libexec /usr/lib /usr/lib/xdg-desktop-portal; do
            [[ -z $frontend && -x $directory/xdg-desktop-portal ]] && frontend=$directory/xdg-desktop-portal
            [[ -z $implementation && -x $directory/xdg-desktop-portal-wlr ]] && implementation=$directory/xdg-desktop-portal-wlr
        done
        for directory in "${LCS_SYSROOT:-}"/usr/share /usr/share; do
            [[ -z $description && -f $directory/xdg-desktop-portal/portals/wlr.portal ]] &&
                description=$directory/xdg-desktop-portal/portals/wlr.portal
        done
        [[ -n $frontend && -n $implementation && -n $description ]] ||
            { echo "SKIP: xdg-desktop-portal-wlr is not installed" >&2; exit $SKIP; }
        mkdir -p "$work/portals" "$XDG_CONFIG_HOME/xdg-desktop-portal-wlr" "$XDG_CONFIG_HOME/xdg-desktop-portal"
        cp "$description" "$work/portals/"
        printf '[screencast]\noutput_name=HEADLESS-1\nchooser_type=none\nmax_fps=30\n' \
            >"$XDG_CONFIG_HOME/xdg-desktop-portal-wlr/config"
        printf '[preferred]\ndefault=wlr\n' >"$XDG_CONFIG_HOME/xdg-desktop-portal/portals.conf"
        serve portal-wlr "${server_env[@]}" "$implementation" -l DEBUG
        wait_for "portal implementation" gdbus introspect --session --dest org.freedesktop.impl.portal.desktop.wlr \
            --object-path /org/freedesktop/portal/desktop
        serve portal env XDG_DESKTOP_PORTAL_DIR="$work/portals" "$frontend" --verbose
        wait_for "portal" bash -c 'gdbus introspect --session --dest org.freedesktop.portal.Desktop \
            --object-path /org/freedesktop/portal/desktop | grep -q portal.ScreenCast'
    fi
    ;;
*)
    echo "unknown session kind: $kind" >&2
    exit 64
    ;;
esac

if [[ -n ${PULSE_SERVER:-} ]]; then
    wait_for "sound server" pactl info
fi
"$@"
