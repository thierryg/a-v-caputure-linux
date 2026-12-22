# Linux Capture Studio

Screenshots and video recordings with sound for the Linux desktop, on X11 and on Wayland.

![Image capture](docs/images/image-capture.png)

## Features

- **Screenshots** of the desktop, a monitor, a region, a window, or the active window: PNG, JPEG, WebP, BMP, TIFF, AVIF.
- **Videos** with pause, countdown, and limits: MP4, MKV, WebM, MOV with H.264, HEVC, AV1, VP9, or VP8.
- **Sound** from microphones, the system output, and single applications, mixed as you like.
- **Every display technology**: X11, the XDG Desktop Portal with PipeWire, native Wayland protocols, and XWayland.
- **Every common sound system**: PulseAudio, PipeWire with WirePlumber, JACK, and ALSA.
- **Hardware encoders** (VA-API, NVENC, Quick Sync, AMF, Vulkan Video, V4L2, Rockchip, Jetson, OpenMAX). The GPUs are detected and tested at each start; software encoding takes over when needed.
- **Seven languages**: English, French, Spanish, German, Dutch, Portuguese, Italian.
- **Private**: offline, no telemetry, and no way around the consent dialogs of Wayland.

| Video recording | Capture sources |
|---|---|
| ![Video recording](docs/images/video-recording.png) | ![Capture sources](docs/images/capture-source.png) |
| **Settings** | **Diagnostics** |
| ![Settings](docs/images/settings.png) | ![Diagnostics](docs/images/diagnostics.png) |
| **History** | **Project page and license** |
| ![History](docs/images/history.png) | ![About dialog](docs/images/about-dialog.png) |

The screenshots come from a virtual display and are updated with `scripts/update-screenshots.sh`.

## Install

```sh
make            # asks before it installs missing dependencies, then builds
make install    # asks about language, tray icon, shortcuts, log file, and AppArmor
```

Debian, Ubuntu, Mint, Fedora, RHEL and its rebuilds, openSUSE, Arch, Gentoo, Alpine, and others are detected automatically. For packages and options, see [Installation](docs/INSTALLATION.md). To remove the program, run `linux-capture-studio-uninstall`; your captures are never deleted.

## Use

```sh
linux-capture-studio                                        # window
linux-capture-studio --capture region                       # select an area
linux-capture-studio --capture monitor --output shot.png
linux-capture-studio --record window --duration 30
linux-capture-studio --diagnostics                          # what works here?
```

| Shortcut | Action |
|---|---|
| Print | Choose: image or video, target, and sound |
| Shift+Print | Region |
| Ctrl+Print | Window |
| Alt+Print | Active window |
| Super+Shift+R | Start or stop recording |

Existing shortcuts are never replaced without your permission.

## What Wayland does not permit

On Wayland, programs cannot see which window is active, where other windows are, or where you click. These functions are therefore disabled there, with an explanation. The complete table is in [Capture backends](docs/CAPTURE_BACKENDS.md).

## Documentation

| Subject | Documents |
|---|---|
| Use | [User guide](docs/USER_GUIDE.md) · [Configuration](docs/CONFIGURATION.md) · [Desktop integration](docs/DESKTOP_INTEGRATION.md) · [Troubleshooting](docs/TROUBLESHOOTING.md) |
| Installation | [Installation](docs/INSTALLATION.md) · [Uninstallation](docs/UNINSTALLATION.md) · [Security and AppArmor](docs/SECURITY.md) |
| Architecture | [Architecture](docs/ARCHITECTURE.md) · [Components](docs/COMPONENT_DIAGRAMS.md) · [Classes](docs/CLASS_DIAGRAMS.md) · [Sequences](docs/SEQUENCE_DIAGRAMS.md) · [Patterns](docs/DESIGN_PATTERNS.md) · [Decisions](docs/ARCHITECTURE_DECISIONS.md) |
| Technology | [Capture](docs/CAPTURE_BACKENDS.md) · [Audio](docs/AUDIO_CAPTURE.md) · [Encoding](docs/ENCODING.md) · [Hardware](docs/HARDWARE_ACCELERATION.md) · [Performance](docs/PERFORMANCE.md) |
| Development | [Development](docs/DEVELOPMENT.md) · [Testing](docs/TESTING.md) · [Interfaces](docs/API_REFERENCE.md) · [Contributing](CONTRIBUTING.md) |
| Research | [Ecosystem](docs/ECOSYSTEM_ANALYSIS.md) · [Competitors](docs/COMPETITIVE_ANALYSIS.md) · [Licenses](docs/OPEN_SOURCE_LICENSE_ANALYSIS.md) |
| State | [Project status](PROJECT_STATUS.md) · [Changelog](CHANGELOG.md) |

PDF editions are in [`docs/pdf`](docs/pdf/); `make docs` creates them.

## License

[MIT](LICENSE). The program uses Qt, FFmpeg, and other libraries under their own licenses. A binary that is linked to a GPL build of FFmpeg, as on Debian and Ubuntu, is covered by the GPL as a whole.
