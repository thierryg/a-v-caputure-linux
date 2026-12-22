# Sequence diagrams

## Screenshot

```mermaid
sequenceDiagram
  actor U as User
  participant C as AppController
  participant W as Worker thread
  participant S as ScreenshotService
  participant I as IImageCapture
  participant E as encodeImage
  participant P as PendingFile
  U->>C: takeScreenshot(target)
  opt region, or window without identifier
    C->>I: freeze the desktop (one frame)
    C->>U: RegionSelector overlay
    U-->>C: chosen area
  end
  C->>C: hide the windows, wait for the delay
  C->>W: runAsync
  W->>S: capture(request)
  S->>I: capture(request, stop)
  I-->>S: exactly one Image
  W->>S: save(image, options, policy)
  S->>E: encode
  S->>P: write, commit
  W-->>C: path (queued signal)
  C-->>U: preview, notification, history
```

No audio backend and no video encoder takes part in this path.

## Video recording

```mermaid
sequenceDiagram
  participant C as AppController
  participant R as RecordingSession
  participant V as IVideoCapture
  participant M as FrameMailbox
  participant F as IMediaWriter
  participant P as PendingFile
  C->>R: run() on the worker thread
  R->>R: validate options, resolve the destination
  R->>V: start(request, mailbox)
  V-->>R: size of the first frame
  R->>P: create the temporary file
  R->>F: open(config)
  F-->>R: EncoderSelection
  R->>R: start the audio sources, then the clock
  par capture thread
    V->>M: onFrame
  and encode loop, at the target rate
    R->>M: take the newest frame
    R->>F: writeVideo(frame or repeat, index)
  end
  C->>R: stop()
  R->>V: stop()
  R->>F: finish()
  R->>P: commit
  R-->>C: RecordingSummary
```

The frame index comes from the recording clock. If encoding falls behind, indices are skipped and counted as dropped; time stamps stay correct. Pausing stops the clock, so a pause leaves no gap in the file.

## Audio during a recording

```mermaid
sequenceDiagram
  participant R as RecordingSession
  participant A as AudioPipeline
  participant B as IAudioBackend
  participant S as Audio source thread
  participant X as AudioMixer
  participant F as IMediaWriter
  R->>A: open(backend, inputs)
  loop each microphone, output, or application
    A->>X: addInput(name, gain)
    A->>B: createCapture().start(source, format, sink)
  end
  R->>A: begin()
  loop every few milliseconds
    S->>X: onSamples
    A->>X: mix(frames elapsed on the recording clock)
    X-->>A: exactly that many frames
    A->>F: writeAudio
  end
  opt a device is unplugged
    S->>X: onSourceLost
    X-->>R: name for the status display, silence follows
  end
  R->>A: finish(elapsed)
```

The other diagrams are next to their subject:

| Diagram | Document |
|---|---|
| Startup, threads, error handling | [Architecture](ARCHITECTURE.md) |
| Portal session | [XDG portals](XDG_PORTALS.md) |
| PipeWire stream life cycle | [PipeWire architecture](PIPEWIRE_ARCHITECTURE.md) |
| X11 capture | [X11 architecture](X11_ARCHITECTURE.md) |
| Installation, removal | [Installation](INSTALLATION.md), [Uninstallation](UNINSTALLATION.md) |
| Settings | [Configuration](CONFIGURATION.md) |
| Encoding pipeline, hardware selection | [Encoding](ENCODING.md), [Hardware acceleration](HARDWARE_ACCELERATION.md) |
