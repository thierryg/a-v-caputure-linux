#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# Exercises the finished program from outside. Run it through private-session.sh.
# Usage: test-program.sh PROGRAM command-line|signals|instance
set -uo pipefail
program=${1:?usage: test-program.sh PROGRAM PART}
part=${2:?missing part: command-line, signals, or instance}
for tool in ffprobe gdbus; do
    command -v $tool >/dev/null || { echo "SKIP: $tool is not installed" >&2; exit 77; }
done
dir=$(mktemp -d "${TMPDIR:-/tmp}/lcs-program.XXXXXX")
gui=
trap '[[ -n $gui ]] && kill "$gui" 2>/dev/null; rm -rf --one-file-system "$dir"' EXIT
failures=0
check() { # DESCRIPTION COMMAND...
    local what=$1
    shift
    if "$@" >/dev/null 2>&1; then echo "ok    $what"; else
        echo "FAIL  $what"
        failures=$((failures + 1))
    fi
}
eventually() { # COMMAND...
    local i
    for ((i = 0; i < 150; i++)); do
        "$@" >/dev/null 2>&1 && return 0
        sleep 0.2
    done
    return 1
}
duration() { ffprobe -v error -show_entries format=duration -of csv=p=0 "$1"; }
codecs() { ffprobe -v error -show_entries stream=codec_type -of csv=p=0 "$1" | sort | tr '\n' ' '; }

if [[ $part == command-line ]]; then
    "$program" --capture desktop --output "$dir/shot.png" >"$dir/out" 2>"$dir/err"
    check "screenshot: exit status 0" test $? -eq 0
    check "screenshot: standard output is the path" test "$(cat "$dir/out")" = "$dir/shot.png"
    check "screenshot: exactly one video frame, no sound" test "$(codecs "$dir/shot.png")" = "video "
    ((failures == 0)) || cat "$dir/err"
    echo original >"$dir/kept.png"
    "$program" --capture desktop --output "$dir/kept.png" >/dev/null 2>&1
    check "an existing file is not replaced" test "$(cat "$dir/kept.png")" = original
    "$program" --no-such-option >/dev/null 2>&1
    check "wrong usage: exit status 64" test $? -eq 64
fi

if [[ $part == signals ]]; then
    for signal in INT TERM; do
        "$program" --record desktop --output "$dir/$signal.mkv" >"$dir/out" 2>"$dir/err" &
        pid=$!
        eventually grep -q 'state="recording"' "$dir/err" || cat "$dir/err"
        sleep 2
        kill -"$signal" "$pid"
        wait "$pid"
        check "SIG$signal: exit status 0" test $? -eq 0
        check "SIG$signal: the file is complete" bash -c "ffmpeg -v error -xerror -i '$dir/$signal.mkv' -f null - && exit 0"
        check "SIG$signal: at least one second long" awk "BEGIN { exit !($(duration "$dir/$signal.mkv" || echo 0) >= 1) }"
        check "SIG$signal: picture and sound" test "$(codecs "$dir/$signal.mkv")" = "audio video "
    done
    check "no temporary file remains" test -z "$(find "$dir" -name '.*' -type f)"
fi

if [[ $part == instance ]]; then
    "$program" >"$dir/gui.log" 2>&1 &
    gui=$!
    name=org.linuxcapture.Studio
    call=(gdbus call --session --timeout 5 --dest "$name" --object-path /org/linuxcapture/Studio --method "$name.Activate")
    check "the window registers its D-Bus name" eventually "${call[@]}" show
    check "a second start hands over and ends" timeout 20 "$program"
    check "the first instance is still running" kill -0 "$gui"
    check "an unknown action is refused" bash -c "[[ \$(${call[*]} nonsense) == *false* ]]"
    "$program" --set video.directory="$dir" >/dev/null 2>&1
    check "a remote action starts a recording" bash -c "[[ \$(${call[*]} record-toggle) == *true* ]]"
    check "the recording runs" eventually grep -q 'state="recording"' "$dir/gui.log"
    sleep 2
    kill -TERM "$gui"
    wait "$gui"
    status=$?
    check "the window ends cleanly on SIGTERM (status $status)" test $status -eq 0
    video=$(grep -o 'path="[^"]*"' "$dir/gui.log" | tail -1 | cut -d'"' -f2)
    [[ -n $video ]] || video=$(find "$HOME" "$dir" \( -name '*.mp4' -o -name '*.mkv' \) | head -1)
    check "SIGTERM finalized the recording" ffprobe -v error "$video"
    gui=
fi
((failures == 0)) && echo "all checks passed"
exit $((failures > 0))
