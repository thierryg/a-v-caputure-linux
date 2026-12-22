# Audio capture

## Backends

| `capture.audioServer` | Sound system | Microphones | System output | Single application |
|---|---|---|---|---|
| `pulseaudio` | PulseAudio, or PipeWire with `pipewire-pulse` | Yes | Yes | Yes |
| `pipewire` | PipeWire with WirePlumber or another session manager | Yes | Yes | Yes |
| `jack` | JACK 1, JACK 2, or the JACK library of PipeWire | Physical inputs | What feeds the physical outputs | Each client with outputs |
| `alsa` | No sound server | Capture devices | Only with the `snd-aloop` kernel module | No |
| `auto` | The first of the above that answers, in this order | | | |

PulseAudio comes first because PulseAudio and PipeWire desktops both offer its protocol. ALSA comes last because it opens a device exclusively and can keep other programs from using it. An explicit choice has no fallback.

```mermaid
flowchart TD
  start[selectAudioBackend] --> pref{Preference}
  pref -->|auto| p{PulseAudio protocol answers?}
  p -->|yes| P[PulseAudioBackend]
  p -->|no| w{PipeWire answers?}
  w -->|yes| W[PipeWireAudioBackend]
  w -->|no| j{JACK server running?}
  j -->|yes| J[JackAudioBackend]
  j -->|no| a{Sound card or default device?}
  a -->|yes| A[AlsaAudioBackend]
  a -->|no| none[AudioUnavailable with every reason]
  pref -->|explicit| one[That backend only]
```

`auto` repeats the search each time sources are listed or a recording starts, so a server may start later or be replaced.

Systems that are not covered natively: OSS and sndio. Both can be reached through their ALSA or PulseAudio bridges.

## How each backend records

- **PulseAudio**: a record stream; monitors of sinks for the system output; `pa_stream_set_monitor_stream` for one application.
- **PipeWire**: a capture `pw_stream` in 32-bit float. `stream.capture.sink` selects an output. A named source is bound to its object, and the stream is not moved to another device if that one disappears.
- **JACK**: two input ports. The real-time callback only copies samples to a lock-free ring buffer. A second thread converts the server's sample rate. Connections are checked twice per second, so a player that starts later is recorded too. The program never starts a JACK server.
- **ALSA**: `plughw` devices with format conversion. Overruns and suspends are recovered; a removed device ends the source.

## Mixing

Every source has its own clock. `AudioMixer` is therefore pulled by the recording clock: a late source contributes silence, and a source that runs ahead loses its oldest samples. After a silence, new samples are placed by their arrival time, so a gap never shifts what follows. Each input has a gain, and the sum is limited to the valid range.

`video.audioOffsetMs` moves the sound relative to the picture, for example for Bluetooth microphones.

## Privacy

Sources are opened only while recording. The page that lists sources reads names, not sound.
