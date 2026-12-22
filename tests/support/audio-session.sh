#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# Runs a command with one private sound system that plays a 440 Hz tone on its output.
# Real sound cards are never opened.
# Usage: private-session.sh x11 audio-session.sh pulseaudio|pipewire|jack|alsa COMMAND [ARG...]
set -euo pipefail
server=${1:?}; shift
work=$XDG_RUNTIME_DIR/audio; mkdir -p "$work"
pids=()
cleanup() { local p; for p in "${pids[@]}"; do kill "$p" 2>/dev/null || true; done; wait 2>/dev/null || true; }
trap cleanup EXIT
skip() { echo "SKIP: $*" >&2; exit 77; }
until_ok() { local i; for ((i = 0; i < 60; i++)); do "$@" >/dev/null 2>&1 && return; sleep 0.1; done; echo "timeout: $*" >&2; tail -n 20 "$work"/*.log >&2; exit 1; }
tone() { # Raw or WAV file with a stereo 440 Hz tone.
    python3 - "$1" "$2" <<'PY'
import math, struct, sys, wave
data = b"".join(struct.pack("<hh", v, v) for v in (int(12000 * math.sin(2 * math.pi * 440 * i / 48000)) for i in range(48000)))
if sys.argv[2] == "raw":
    open(sys.argv[1], "wb").write(data * 20)
else:
    with wave.open(sys.argv[1], "wb") as w:
        w.setnchannels(2); w.setsampwidth(2); w.setframerate(48000); w.writeframes(data * 20)
PY
}
case $server in
pulseaudio) # Started by private-session.sh, with the tone on "speakers".
    [[ -n ${PULSE_SERVER:-} ]] || skip "pulseaudio is not installed" ;;
pipewire)
    unset PULSE_SERVER
    for program in pipewire wireplumber pw-play pw-cli; do
        command -v "$program" >/dev/null || skip "$program is not installed"
    done
    pipewire >"$work/pipewire.log" 2>&1 & pids+=($!)
    until_ok test -S "$XDG_RUNTIME_DIR/pipewire-0"
    "$(dirname "$0")/private-wireplumber.sh" >"$work/wireplumber.log" 2>&1 & pids+=($!)
    # As with real hardware, the microphone has a higher priority than the monitor of a sink.
    # pw-cli deletes its nodes when it exits, so it stays connected.
    mkfifo "$work/pw-cli"
    pw-cli <"$work/pw-cli" >"$work/pw-cli.log" 2>&1 & pids+=($!)
    exec 8>"$work/pw-cli"
    echo 'create-node adapter { factory.name=support.null-audio-sink node.name=speakers node.description=Speakers media.class=Audio/Sink audio.position=[FL FR] priority.session=1000 }' >&8
    echo 'create-node adapter { factory.name=support.null-audio-sink node.name=microphone node.description=Microphone media.class=Audio/Source/Virtual audio.position=[FL FR] priority.session=2000 }' >&8
    until_ok bash -c 'pw-cli ls Node | grep -q microphone'
    sleep 0.5
    tone "$work/tone.wav" wav
    # Without a target: it goes to the default sink, and old versions accept only numbers.
    pw-play "$work/tone.wav" >"$work/play.log" 2>&1 & pids+=($!)
    sleep 1 ;;
jack)
    unset PULSE_SERVER
    for program in jackd jack_lsp; do
        command -v "$program" >/dev/null || skip "$program is not installed"
    done
    export JACK_DEFAULT_SERVER=lcs-test-$$ JACK_NO_AUDIO_RESERVATION=1 JACK_NO_START_SERVER=1
    jackd --no-realtime --name "$JACK_DEFAULT_SERVER" -d dummy --rate 44100 --period 512 >"$work/jackd.log" 2>&1 & pids+=($!)
    until_ok jack_lsp ;;
alsa)
    unset PULSE_SERVER
    tone "$work/tone.raw" raw
    # A complete private configuration: "default" reads the tone from a file. No card is defined.
    cat >"$work/asound.conf" <<CONF
pcm.sink { type null }
pcm.tone { type file slave.pcm "sink" file "/dev/null" infile "$work/tone.raw" format "raw" }
pcm.default { type plug slave { pcm "tone" format S16_LE rate 48000 channels 2 } }
CONF
    export ALSA_CONFIG_PATH=$work/asound.conf ;;
*) echo "unknown sound system: $server" >&2; exit 64 ;;
esac
"$@"
