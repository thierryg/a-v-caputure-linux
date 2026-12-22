# ADR-0003: Several audio backends behind one interface

- **Status:** Accepted
- **Date:** 2026-12-22

## Context

Linux has several sound systems: PulseAudio, PipeWire with a session manager, JACK, and plain ALSA. The PulseAudio protocol reaches the first two, but not JACK, not PipeWire without `pipewire-pulse`, and not a system without a sound server.

## Decision

Four backends implement `IAudioBackend`: PulseAudio protocol, native PipeWire, JACK, and ALSA. `selectAudioBackend()` uses the first one that answers, in this order. The setting `capture.audioServer` forces one of them.

## Rationale

- The PulseAudio protocol is the most widespread; the server converts formats and offers monitors and single applications.
- Native PipeWire covers installations that leave out the compatibility daemon.
- JACK is used in studios, where nothing else owns the sound card.
- ALSA comes last: it opens devices exclusively.
- The mixer is independent of the backend, so synchronization is implemented once.

## Consequences

- PipeWire, JACK, and ALSA are optional at build time; libpulse is required.
- System output without a sound server needs the kernel module `snd-aloop`. The program explains this instead of recording silence.
- OSS and sndio are not covered natively.
- Each backend is tested with a private server and a 440 Hz tone.
