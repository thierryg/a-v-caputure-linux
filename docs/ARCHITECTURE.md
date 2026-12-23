# Architecture

Linux Capture Studio is one desktop process. It takes screenshots and records videos through one of several interchangeable capture backends, and records sound through one of several interchangeable audio backends. This document describes the software as it is implemented; the reasons are in [Architecture decisions](ARCHITECTURE_DECISIONS.md).

## System overview

```mermaid
flowchart TB
  user([User])
  subgraph app[linux-capture-studio]
    gui[GUI, CLI, tray, shortcuts]
    core[Use cases: screenshot and recording]
    cap[Capture backends]
    aud[Audio backends]
    enc[Image and video encoders]
  end
  subgraph session[Desktop session]
    x[X server]
    comp[Wayland compositor]
    portal[XDG Desktop Portal]
    pw[PipeWire]
    snd[PulseAudio, JACK, or ALSA]
  end
  files[(Images, videos, settings, history)]
  user --> gui --> core
  core --> cap & aud & enc
  cap -->|XCB, MIT-SHM| x
  cap -->|D-Bus: consent| portal
  cap -->|video frames| pw
  cap -->|screencopy protocols| comp
  portal --> comp
  aud --> pw & snd
  enc --> files
```

## Layers

Each layer is one or more static libraries. The link dependencies in CMake define the allowed direction; using a symbol of a higher layer fails at link time. See [Component diagrams](COMPONENT_DIAGRAMS.md).

| Layer | Library | Directory | Responsibility | External dependencies |
|---|---|---|---|---|
| Domain | `lcs_domain` | `src/core`, `src/domain` | Errors, logging, geometry, images, formats, output paths, recording states | None |
| Capture | `lcs_capture`, `lcs_portal` | `src/capture` | X11, native Wayland, portal and PipeWire | XCB, Wayland, PipeWire, Qt D-Bus |
| Audio | `lcs_audio` | `src/audio` | Sound sources, mixing | libpulse, PipeWire, JACK, ALSA |
| Encoding | `lcs_encoding` | `src/encoding` | Image files; video through FFmpeg | libav\*, libpng, libjpeg, libwebp, libtiff, libavif |
| Playback | `lcs_playback` | `src/playback` | Player for the gallery, reading files back | libav\*, libpulse, ALSA, libavif |
| Use cases | `lcs_application` | `src/application` | Screenshot, recording, output policy | None |
| Platform and configuration | `lcs_platform`, `lcs_configuration`, `lcs_services` | `src/platform`, `src/configuration`, `src/diagnostics` | Session detection, backend choice, settings, history, diagnostics | Qt Core |
| Desktop | `lcs_desktop` | `src/desktop` | Notifications, shortcuts, autostart, single instance, other applications | Qt D-Bus, XCB |
| Presentation | `lcs_gui` | `src/gui`, `src/cli` | Windows, command line | Qt Widgets |
| Composition root | executable | `src/main.cpp` | The only place that names concrete classes | All |

Rules that the code follows:

1. Capture and encoding do not know each other. `RecordingSession` connects them.
2. The user interface never asks which display server is running. It asks the `CapabilityMatrix` of the active backend.
3. Every fallible function returns `Result<T>`; no exception crosses a layer.
4. Collaborators are injected through constructors, so that each one can be replaced in a test.

## Startup

```mermaid
sequenceDiagram
  participant M as main()
  participant CLI as parseCommandLine
  participant SI as SingleInstance
  participant S as JsonSettingsStore
  participant B as selectBackend
  participant A as selectAudioBackend
  participant C as AppController
  M->>CLI: arguments
  alt help, version, or a setting
    CLI-->>M: print or save, then exit
  end
  opt window, tray, or desktop shortcut
    M->>SI: forward(action)
    SI-->>M: true if another instance took it, then exit
  end
  M->>M: block SIGINT and SIGTERM, create QApplication
  M->>S: load()
  M->>B: session type, preference, factories
  B-->>M: capture backend, or the reason why there is none
  M->>A: preference, factories
  A-->>M: audio backend (never null)
  M->>C: inject everything
  C-->>M: run the event loop
```

A missing capture backend does not end the program. The window opens and explains the problem on the Diagnostics page.

## Threads

```mermaid
flowchart LR
  subgraph GUI thread
    ui[Widgets, AppController]
  end
  subgraph Worker thread
    run[RecordingSession.run: paced encode loop]
  end
  subgraph Capture thread
    grab[PacedVideoCapture or PipeWire loop]
  end
  subgraph Audio pull thread
    mix[AudioMixer.mix, writeAudio]
  end
  subgraph Audio server threads
    src[One callback per source]
  end
  grab -->|FrameMailbox, triple buffer| run
  src -->|bounded queue per source| mix
  mix -->|mutex in the media writer| run
  run -->|queued signals| ui
  ui -->|stop, pause: condition variable| run
```

| Thread | Created by | Blocks on | Ends when |
|---|---|---|---|
| GUI | Process | Event loop only | Quit |
| Worker | `AppController` (`std::jthread`) | Portal dialog, encoding | The operation ends |
| Capture | `PacedVideoCapture`, or the PipeWire thread loop | Display server | `IVideoCapture::stop()` returns |
| Audio source | libpulse, PipeWire, or JACK loop; a thread for ALSA | Audio server | `IAudioCapture::stop()` returns |
| Audio pull | `RecordingSession::AudioPipeline` | Recording clock | `finish()` |

Lock order: an audio source thread holds the lock of its mixer input while it asks the session for the elapsed time. Code that holds the session mutex must therefore never call the mixer. ThreadSanitizer checks this in `make test-tsan`.

`stop()` has one contract everywhere: when it returns, no callback is running and none follows. Only the GUI thread touches widgets, and it never waits for a display, audio, or encoding call.

## Error handling

```mermaid
flowchart TD
  op[Fallible operation] -->|Result with Error| layer{Can this layer recover?}
  layer -->|encoder rejected| next[Try the next encoder]
  layer -->|audio source lost| silence[Continue with silence and warn]
  layer -->|source closed, disk almost full| fin[Finalize the file and publish it]
  layer -->|no| up[Return the Error to the caller]
  up --> ctl[AppController.failed]
  fin --> ctl
  ctl --> log[Logger: code, category, message]
  ctl --> text[Text: translated message by ErrorCode]
  text --> dlg[Dialog, or stderr and exit status in the CLI]
```

`ErrorCode` is a stable identifier. The English message of an `Error` is for logs; the interface shows a translated text that belongs to the code. A recording that ends early still produces a playable file, and `RecordingSummary::interruption` holds the reason.

## Output files

`PendingFile` creates the output under a temporary name in the destination directory (mode 0600, `O_EXCL`) and publishes it with one atomic step. A crash never leaves a truncated file under the final name, and a file that appeared in the meantime is never replaced.

## Extension points

| To add | Implement | Register in |
|---|---|---|
| Capture backend | `ICaptureBackend` | `BackendFactories` in `main.cpp`, `selectBackend()` |
| Audio backend | `IAudioBackend`, `IAudioCapture` | `audioServerFactories()` |
| Image format | `IImageEncoder` | `createImageEncoder()` |
| Video encoder | A row in `encoderCandidates()` | — |
| Language | One `.ts` file | `resources/CMakeLists.txt`, see [Internationalization](INTERNATIONALIZATION.md) |
| Setting | A field and one line in `visitSettings()` | Settings page |

## Related documents

[Class diagrams](CLASS_DIAGRAMS.md) · [Sequence diagrams](SEQUENCE_DIAGRAMS.md) · [Design patterns](DESIGN_PATTERNS.md) · [Capture backends](CAPTURE_BACKENDS.md) · [Audio capture](AUDIO_CAPTURE.md) · [Encoding](ENCODING.md) · [Security](SECURITY.md)
