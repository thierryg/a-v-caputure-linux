#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# Takes the screenshots of the documentation in a virtual X server with an empty home
# directory, so that no real desktop content can appear in them.
# Usage: update-screenshots.sh PROGRAM [OUTPUT_DIR]
set -euo pipefail
program=$(readlink -f "${1:?usage: update-screenshots.sh PROGRAM [OUTPUT_DIR]}")
root=$(cd "$(dirname "$0")/.." && pwd)
output=$(readlink -f "${2:-$root/docs/images}")
if [[ -z ${LCS_IN_SESSION:-} ]]; then
    LCS_IN_SESSION=1 exec "$root/tests/support/private-session.sh" x11 "$(readlink -f "$0")" "$program" "$output"
fi
home=$(mktemp -d); trap 'rm -rf "$home"' EXIT
export HOME=$home XDG_CONFIG_HOME=$home/.config XDG_STATE_HOME=$home/.local/state LC_ALL=C.UTF-8
unset XDG_DATA_HOME
xsetroot -solid '#30475e' 2>/dev/null || true
mkdir -p "$home/Pictures/Screenshots" "$XDG_CONFIG_HOME/linux-capture-studio"
echo '{"general": {"theme": "light"}}' >"$XDG_CONFIG_HOME/linux-capture-studio/config.json"
"$program" --capture monitor --output "$home/Pictures/Screenshots/Capture_2026-01-01.png" >/dev/null 2>&1
"$program" >"$home/log" 2>&1 & pid=$!
window=
for ((i = 0; i < 100; i++)); do
    window=$(xdotool search --onlyvisible --name '^Linux Capture Studio$' | tail -n 1) && [[ -n $window ]] && break
    sleep 0.1
done
[[ -n $window ]] || { echo "screenshots: the window did not appear" >&2; tail -n 5 "$home/log" >&2; exit 1; }
xdotool windowsize "$window" 980 700 windowmove "$window" 40 30 windowactivate "$window"
sleep 1
shot() { # NAME
    sleep 0.7
    ffmpeg -nostdin -loglevel error -y -f x11grab -draw_mouse 0 -window_id "$window" -i "$DISPLAY" \
        -frames:v 1 "$output/$1.png"
}
xdotool mousemove --window "$window" 90 40 click 1
names=(image-capture video-recording gallery capture-source settings history diagnostics about)
for name in "${names[@]}"; do shot "$name"; xdotool key --window "$window" Down; done
xdotool mousemove --window "$window" 582 651 click 1 # "Project page and license…"
dialog=
for ((i = 0; i < 50; i++)); do
    dialog=$(xdotool search --onlyvisible --name '^About Linux Capture Studio$' | tail -n 1) && [[ -n $dialog ]] && break
    sleep 0.1
done
[[ -n $dialog ]] || { echo "screenshots: the About dialog did not appear" >&2; exit 1; }
window=$dialog
shot about-dialog
kill "$pid"; wait "$pid" 2>/dev/null || true
ls "$output"
