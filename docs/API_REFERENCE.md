# API reference

The program has no public library. This page lists the internal interfaces that a contributor implements or calls. The headers hold the complete comments in Doxygen format.

| Interface | Header | Contract |
|---|---|---|
| `ICaptureBackend` | `src/capture/interfaces/CaptureBackend.h` | Factory of one display technology. `windowProvider()` may return `nullptr` |
| `IImageCapture` | same | `capture()` returns one image; it blocks and can be cancelled |
| `IVideoCapture` | same | `start()` blocks until the first frame size is known; after `stop()` no callback follows |
| `IFrameSink` | same | `onFrame()` runs on a backend thread; the view is valid during the call only |
| `IFrameGrabber` | `src/capture/PacedVideoCapture.h` | `grab()` returns a frame, or nothing if the content did not change |
| `IAudioBackend`, `IAudioCapture`, `IAudioSink` | `src/audio/AudioCapture.h` | Interleaved 32-bit float in the requested rate and channel count |
| `selectAudioBackend()` | `src/audio/AudioServer.h` | Never null |
| `AudioMixer` | `src/audio/AudioMixer.h` | `mix(n)` returns exactly `n` sample frames |
| `IImageEncoder`, `encodeImage()` | `src/encoding/image/ImageEncoder.h` | Stateless; encodes to memory |
| `IMediaWriter` | `src/encoding/video/MediaWriter.h` | `writeVideo(nullptr, i)` repeats the last picture; `finish()` completes the file |
| `detectGraphics`, `whyUnusable` | `src/encoding/video/GpuDetector.h` | Finds the GPUs in sysfs and explains why a technology cannot work |
| `detectHardware` | `src/diagnostics/DiagnosticReport.h` | GPUs and usable hardware encoders; run at each start on a worker thread |
| `EncoderSelector` | `src/encoding/video/EncoderSelector.h` | Returns the encoder and every rejected candidate with its reason |
| `ScreenshotService`, `RecordingSession` | `src/application` | Use cases without any user interface |
| `OutputPolicy`, `PendingFile` | `src/application`, `src/domain` | Destination and atomic publication |
| `ISettingsStore`, `visitSettings()` | `src/configuration` | Load, save, enumerate |
| `Result<T>`, `Error` | `src/core` | See [ADR-0005](adr/ADR-0005-error-model.md) |

## Example

```cpp
auto backend = lcs::createX11CaptureBackend();
if (!backend) {
    std::cerr << backend.error().describe() << '\n';
    return 1;
}
lcs::ScreenshotService service(**backend);
const auto image = service.capture({}, {});          // The entire desktop.
if (image) {
    lcs::OutputPolicy policy;
    policy.directory = "/tmp";
    const auto path = lcs::ScreenshotService::save(*image, {}, policy, {});
}
```
