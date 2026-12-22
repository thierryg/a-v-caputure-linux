# Requirements

Status: ✔ implemented and covered by a test or a check named here; ◐ implemented with a limit; the evidence and dates are in [Project status](../PROJECT_STATUS.md).

## Functional

| ID | Requirement | Status | Verified by |
|---|---|---|---|
| F-01 | Screenshot: exactly one frame, without sound | ✔ | Unit, X11, portal tests |
| F-02 | Video with sound | ✔ | `RecordingTests`, `MediaWriterTests` |
| F-03 | Targets: desktop, monitor, region, window, active window | ◐ Depends on the display system, see [Capture backends](CAPTURE_BACKENDS.md) | X11, Wayland, portal tests |
| F-04 | Region overlay and graphical window selection | ✔ | GUI tests |
| F-05 | PNG, JPEG, WebP, BMP, TIFF, AVIF | ✔ | `ImageEncoderTests` |
| F-06 | MP4, MKV, WebM, MOV with H.264, HEVC, AV1, VP9, VP8 | ✔ | Every valid combination, checked with ffprobe |
| F-07 | AAC, Opus, FLAC, PCM | ✔ | Same |
| F-08 | Microphone, system sound, application, mixtures | ◐ ALSA alone cannot record applications | Audio tests with four sound systems |
| F-09 | Hardware encoders with explained fallback | ◐ Selection is tested; real hardware depends on the computer | `EncoderSelectorTests` |
| F-10 | Pause, resume, stop, limits, countdown, status | ✔ | `RecordingTests`, GUI tests |
| F-11 | Persistent settings | ✔ | `ConfigurationTests` |
| F-12 | Seven languages | ✔ | GUI tests |
| F-13 | Shortcuts without silent replacement | ✔ | `test_shortcuts.py` |
| F-14 | Optional tray icon, asked for by the installer | ✔ | `test-install.sh`, GUI tests |
| F-15 | Log file in `/var/log` with rotation | ✔ | Manual test in a virtual machine |

## Quality

| ID | Requirement | Verified by |
|---|---|---|
| Q-01 | The GUI thread never waits for capture or encoding | Design; see [Architecture](ARCHITECTURE.md) |
| Q-02 | No memory leak in our code | `make test-asan` |
| Q-03 | No data race or lock inversion in the unit tests | `make test-tsan` |
| Q-04 | A crash leaves no truncated final file | `OutputPathTests` |
| Q-05 | No privileges in normal use; offline | AppArmor profile without network |
| Q-06 | Builds on the large distribution families | `scripts/test-distributions.sh` |

## Limits of the platforms

See the table in [Capture backends](CAPTURE_BACKENDS.md). A limit of Wayland is shown in the interface and never hidden or bypassed.
