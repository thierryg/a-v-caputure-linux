# Class diagrams

Only members that explain the design are shown. The headers are the complete reference; see [API reference](API_REFERENCE.md).

## Use cases

```mermaid
classDiagram
  class AppController {
    +takeScreenshot(target, overrides)
    +startRecording(target, overrides)
    +pauseRecording()
    +stopRecording()
    +performAction(action)
  }
  class ScreenshotService {
    +capture(request, stop) Result~Image~
    +save(image, options, policy, context)$ Result~path~
  }
  class RecordingSession {
    +run() Result~RecordingSummary~
    +pause()
    +resume()
    +stop()
    +status() RecordingStatus
  }
  class AudioPipeline
  class FrameMailbox {
    +onFrame(frame)
    +take() Image
  }
  class AudioMixer {
    +addInput(name, gain) IAudioSink
    +mix(frames) samples
  }
  class OutputPolicy {
    +resolve(context, extension) Result~path~
  }
  class PendingFile {
    +commit(overwrite) Status
  }
  AppController --> ScreenshotService
  AppController --> RecordingSession
  RecordingSession *-- FrameMailbox
  RecordingSession *-- AudioPipeline
  AudioPipeline *-- AudioMixer
  RecordingSession --> OutputPolicy
  RecordingSession --> PendingFile
  ScreenshotService --> OutputPolicy
  ScreenshotService --> PendingFile
  RecordingSession --> IVideoCapture
  RecordingSession --> IMediaWriter
  RecordingSession --> IAudioBackend
  ScreenshotService --> ICaptureBackend
```

## Audio

```mermaid
classDiagram
  class IAudioBackend {
    <<interface>>
    +serverDescription() Result~string~
    +sources() Result~AudioSource[]~
    +createCapture() IAudioCapture
  }
  class IAudioCapture {
    <<interface>>
    +start(source, format, sink) Status
    +stop()
  }
  class IAudioSink {
    <<interface>>
    +onSamples(samples)
    +onSourceLost(error)
  }
  IAudioBackend <|.. AutomaticAudioBackend
  IAudioBackend <|.. PulseAudioBackend
  IAudioBackend <|.. PipeWireAudioBackend
  IAudioBackend <|.. JackAudioBackend
  IAudioBackend <|.. AlsaAudioBackend
  IAudioBackend <|.. MissingAudioBackend
  AutomaticAudioBackend o-- IAudioBackend : tries in order
  IAudioBackend ..> IAudioCapture : creates
  IAudioCapture --> IAudioSink : delivers to
```

## Encoding

```mermaid
classDiagram
  class IImageEncoder {
    <<interface>>
    +encode(image, options) Result~ByteBuffer~
  }
  IImageEncoder <|.. PngEncoder
  IImageEncoder <|.. JpegEncoder
  IImageEncoder <|.. WebpEncoder
  IImageEncoder <|.. BmpEncoder
  IImageEncoder <|.. TiffEncoder
  IImageEncoder <|.. AvifEncoder
  class IMediaWriter {
    <<interface>>
    +open(config) Result~EncoderSelection~
    +writeVideo(frame, index) Status
    +writeAudio(samples) Status
    +finish() Status
  }
  IMediaWriter <|.. FfmpegMediaWriter
  FfmpegMediaWriter *-- VideoEncoder
  FfmpegMediaWriter *-- AudioEncoder
  FfmpegMediaWriter ..> EncoderSelector
  EncoderSelector o-- GraphicsInventory
  GraphicsInventory *-- GpuDevice
  class GraphicsInventory {
    +vector~GpuDevice~ gpus
    +find(id) GpuDevice
  }
  class GpuDevice {
    +GpuVendor vendor
    +string id
    +path renderNode
    +bool accessible
  }
  class EncoderSelector {
    -Probe probe
    +select(options, size) Result~EncoderSelection~
  }
```

## Settings and desktop

```mermaid
classDiagram
  class ISettingsStore {
    <<interface>>
    +load() Result~Settings~
    +save(settings) Status
  }
  ISettingsStore <|.. JsonSettingsStore
  ISettingsStore <|.. OverlaySettingsStore
  OverlaySettingsStore o-- ISettingsStore : adds command line values
  class IGlobalShortcuts {
    <<interface>>
    +setBindings(bindings) failures
    +activated(action)
  }
  IGlobalShortcuts <|.. X11Shortcuts
  IGlobalShortcuts <|.. PortalShortcuts
  AppController --> ISettingsStore
  AppController --> IGlobalShortcuts
  AppController --> HistoryRepository
```

The capture interfaces have their own diagram in [Capture backends](CAPTURE_BACKENDS.md).
