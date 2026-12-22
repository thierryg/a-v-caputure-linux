# Design patterns

A pattern is used where it removes a concrete problem. This table lists each one with its location and purpose.

| Pattern | Where | Problem it solves |
|---|---|---|
| Abstract Factory | `ICaptureBackend`, `IAudioBackend` | A display or sound system supplies a family of matching objects |
| Strategy | `IImageEncoder`, `ISourceCapture`, `IGlobalShortcuts` | Interchangeable algorithms behind one interface |
| Factory Method | `createImageEncoder()`, `createFfmpegMediaWriter()` | Construction without naming the class |
| Proxy | `AutomaticAudioBackend` | The sound server is looked up on each use, so it may start later |
| Null Object | `MissingAudioBackend` | A backend that was not compiled in explains itself instead of being a null pointer |
| Observer | `IFrameSink`, `IAudioSink`, Qt signals | Producers do not know their consumers |
| Decorator | `CroppingSink`, `OverlaySettingsStore` | Adds a crop or command line values without changing the wrapped object |
| Template Method | `PacedVideoCapture` with `IFrameGrabber` | X11 and native Wayland share the paced loop and differ only in one grab |
| State | `RecordingState`, `nextState()` | One table defines all legal transitions |
| Repository | `ISettingsStore`, `HistoryRepository` | Storage format hidden from the use cases |
| Facade | `AppController`, `encodeImage()` | The interface sees one object instead of all use cases |
| Visitor | `visitSettings()` | Loading, saving, and `--set` share one list of settings |
| RAII | `Handle.h`, `PendingFile`, `ScreenCastSessionPtr` | C resources and portal sessions are always released |
| Dependency Injection | `ControllerDependencies`, `RecordingDependencies` | Tests replace the screen, the sound, and the encoder |

## Recording states

```mermaid
stateDiagram-v2
  [*] --> Idle
  Idle --> Starting: Start
  Starting --> Recording: Started
  Recording --> Paused: Pause
  Paused --> Recording: Resume
  Recording --> Stopping: Stop
  Paused --> Stopping: Stop
  Starting --> Stopping: Stop
  Stopping --> Idle: Finished
  Starting --> Idle: Fail
  Recording --> Idle: Fail
  Paused --> Idle: Fail
  Stopping --> Idle: Fail
```

## Patterns that were not used

- **Singleton**, except for `Logger`: C callbacks have no access to the composition root. See [ADR-0006](adr/ADR-0006-logging.md).
- **Plugin system**: nobody asked for third-party extensions, and it would add an ABI and a way to load foreign code.
