# Competitive Analysis

Research date: 2026-12-22. This document answers twelve questions and recommends an architecture. Rankings are **analysis** based on source reading, not on tests. Facts carry a source number.

## 1. Which project is the closest functional competitor?

**KDE Spectacle.** It takes screenshots of regions, windows, and screens, annotates them, and records video to WebM, MP4, WebP, or GIF [1][2]. It can record system audio and the microphone [3].

Two limits leave room for another tool. Spectacle depends on KWin interfaces, and recording is not available on X11 [4].

Other partial competitors:

| Project | Overlap | Gap |
| --- | --- | --- |
| GPU Screen Recorder | Recording and screenshots on X11 and Wayland [5] | Command line only; separate UI |
| vokoscreenNG | Detailed recording on X11 and Wayland [6] | Not focused on screenshots |
| Flameshot | Screenshots and annotation [7] | No recording |
| OBS Studio | All recording needs [8] | Built for scenes and streaming |

## 2. Which project has the most interesting architecture?

**OBS Studio.** Sources, encoders, outputs, and services are separate object types behind one core library. Graphics, video, and audio each have a thread [8]. The plugin list shows the result: X11, PipeWire, PulseAudio, x264, and NVENC are independent modules [9].

## 3. Which is the best Wayland reference?

**The OBS Studio `linux-pipewire` plugin** for a portal client in C. It checks the portal version before it uses restore tokens, reads the available source types and cursor modes, and handles DMA-BUF and explicit synchronization [10][11].

**Kooha** is the best compact example. Its pipeline file shows the path from the portal file descriptor to the encoder [12].

## 4. Which is the best X11 reference?

**SimpleScreenRecorder** for recording: MIT-SHM with a GetImage fallback, and cursor blending through XFixes [13]. The **OBS Studio `linux-capture` plugin** is the better model for XCB code [14]. For screenshots, **maim** covers windows, cursor, and off-screen pixels [15].

## 5. Which has the best multimedia architecture?

**OBS Studio.** Encoded packets go to several outputs without a second encoding, and a bounded queue protects memory [8]. GStreamer applications such as Kooha get a comparable structure from the framework with much less code [16].

## 6. Which has the best A/V synchronization approach?

**SimpleScreenRecorder.** Its synchronizer documents every constant [17]:

1. Audio timestamps are filtered to remove noise.
2. Drift is the difference between the sample count and the elapsed time.
3. A PI controller corrects the drift gradually.
4. An error above 50 ms triggers the insertion of silence.
5. At most 30 video frames are buffered.

OBS Studio solves a different part of the problem well: it interleaves packets and removes premature packets at the start [18].

## 7. Which has the most interesting hardware acceleration?

| Project | Approach | Source |
| --- | --- | --- |
| GPU Screen Recorder | Capture and encoding on the GPU; VA-API, NVENC, experimental Vulkan video | [5] |
| wl-screenrec | DMA-BUF frames, GPU conversion, VA-API encoding; no CPU copy | [19] |
| GNOME Shell | VA-API pipelines first, software fallback, crash blocklist | [20] |

GPU Screen Recorder has the widest vendor coverage. The GNOME Shell fallback is the easiest idea to adopt.

## 8. Which projects deserve study at source level?

| Priority | Project | Files |
| --- | --- | --- |
| 1 | OBS Studio | `plugins/linux-pipewire`, `libobs/obs-output.c`, `plugins/linux-capture` |
| 2 | SimpleScreenRecorder | `src/AV/Output/Synchronizer.cpp`, `src/AV/Input/X11Input.cpp` |
| 3 | KDE Spectacle | `src/Platforms` |
| 4 | Kooha | `src/pipeline.rs`, `profiles.yml` |
| 5 | GNOME Shell | `screencastService.js` |
| 6 | Flameshot | `src/utils/screengrabber.cpp` |
| 7 | wf-recorder | `src/frame-writer.cpp`; MIT license [21] |

Most of these projects use the GPL. Study is allowed; copying code into an MIT project is not. See the [license analysis](OPEN_SOURCE_LICENSE_ANALYSIS.md).

## 9. Which libraries should be reused?

- **Qt 6** for the GUI, D-Bus, and translations [22].
- **XCB** for X11 [23].
- **libpipewire** for video streams [24].
- **libpulse** for audio on PulseAudio and PipeWire [25][26].
- **FFmpeg libraries** for encoding and muxing [27].
- **Image libraries,** mainly through Qt or directly where options are needed.

The [recommended stack](RECOMMENDED_TECHNOLOGY_STACK.md) gives the reasons.

## 10. Which approaches should be avoided?

1. Calling the GNOME Shell screenshot service directly. Unlisted callers are rejected [28].
2. Using the KWin private protocol. Its description forbids it [29].
3. Building on `wlr-screencopy`. It is deprecated [30].
4. Requiring root for ordinary recording. `kmsgrab` needs elevated rights [31].
5. Recording audio and video separately and merging them later [32].
6. Asking users to type a PipeWire source [33].
7. Assuming that all portal backends offer ScreenCast [34].

## 11. Which functional gaps exist?

| Gap | Evidence |
| --- | --- |
| One GUI for detailed screenshots and detailed recording on X11, GNOME, and KDE | No inspected project covers all of them; see the [feature matrix](APPLICATION_COMPARISON.md) |
| Region recording on every portal desktop | The portal has no region source type [35] |
| Clear diagnostics for missing portal backends | Flameshot started to add them in version 15 [36] |
| Reliable window recording | Experimental in Kooha [37] |
| Click visualization | Documented by one inspected recorder [6] |

## 12. How can the application differentiate itself?

1. **Honest capability detection.** Show only the modes that the session supports, and give the reason for the others.
2. **One engine for images, video, GUI, and CLI.**
3. **Detailed encoding settings with safe defaults.** Offer only encoders that open successfully on the machine.
4. **Built-in diagnostics.** Report the session type, portal versions, backends, and encoders.
5. **Testability.** Record from a synthetic source in continuous integration.
6. **Permissive license.** MIT source code with clear rules for binary packages.

Click visualization on Wayland is not promised. Whether a portal client can observe clicks outside its own window was `Not verified`.

## Recommendation for the final architecture

Combine ideas, and write independent code:

| Element | Idea taken from | Adaptation |
| --- | --- | --- |
| Separate capture, encoding, and output | OBS Studio | Internal C++ interfaces instead of a plugin ABI |
| Loader with a null backend | Spectacle | Adds portal and XCB backends |
| Timestamp-based synchronization | SimpleScreenRecorder | New implementation around a monotonic clock |
| Encoder candidates with fallback | GNOME Shell | Applied to FFmpeg encoders |
| Portal errors as explicit states | Flameshot | Typed errors shown by the GUI and the CLI |
| Capability-based choice of tools | gscreenshot | Applied to native backends |

```mermaid
flowchart LR
    CAP[Capture backends] --> Q1[Bounded video queue]
    AUD[Audio source] --> Q2[Audio queue]
    Q1 --> SYN[Timing and conversion]
    Q2 --> SYN
    SYN --> ENC[Encoders]
    ENC --> MUX[Muxer]
    MUX --> F[File]
```

No project should be copied as a whole. OBS Studio's scene graph and plugin system are larger than this application needs. SimpleScreenRecorder has no tagged release with PipeWire [38]. Spectacle is tied to KWin. The decision is recorded in [ADR-0001](adr/ADR-0001-capture-backend-architecture.md).

## References

- [1] KDE Spectacle, ImagePlatformKWin.cpp. <https://invent.kde.org/plasma/spectacle/-/blob/master/src/Platforms/ImagePlatformKWin.cpp>
- [2] KDE Spectacle, VideoPlatform.h (formats). <https://invent.kde.org/plasma/spectacle/-/blob/master/src/Platforms/VideoPlatform.h>
- [3] KDE Spectacle, VideoPlatformWayland.cpp. <https://invent.kde.org/plasma/spectacle/-/blob/master/src/Platforms/VideoPlatformWayland.cpp>
- [4] KDE Spectacle, PlatformLoader.cpp. <https://invent.kde.org/plasma/spectacle/-/blob/master/src/Platforms/PlatformLoader.cpp>
- [5] GPU Screen Recorder README. <https://git.dec05eba.com/gpu-screen-recorder/about/>
- [6] vokoscreenNG README. <https://github.com/vkohaupt/vokoscreenNG#readme>
- [7] Flameshot README. <https://github.com/flameshot-org/flameshot/blob/HEAD/README.md>
- [8] OBS Studio backend design. <https://docs.obsproject.com/backend-design>
- [9] OBS Studio, plugins/CMakeLists.txt. <https://github.com/obsproject/obs-studio/blob/HEAD/plugins/CMakeLists.txt>
- [10] OBS Studio, linux-pipewire/screencast-portal.c. <https://github.com/obsproject/obs-studio/blob/HEAD/plugins/linux-pipewire/screencast-portal.c>
- [11] OBS Studio, linux-pipewire/pipewire.c. <https://github.com/obsproject/obs-studio/blob/HEAD/plugins/linux-pipewire/pipewire.c>
- [12] Kooha, src/pipeline.rs. <https://github.com/SeaDve/Kooha/blob/HEAD/src/pipeline.rs>
- [13] SimpleScreenRecorder, X11Input.cpp. <https://github.com/MaartenBaert/ssr/blob/HEAD/src/AV/Input/X11Input.cpp>
- [14] OBS Studio, xshm-input.c. <https://github.com/obsproject/obs-studio/blob/HEAD/plugins/linux-capture/xshm-input.c>
- [15] maim README. <https://github.com/naelstrof/maim/blob/HEAD/README.md>
- [16] Kooha, profiles.yml. <https://github.com/SeaDve/Kooha/blob/HEAD/data/resources/profiles.yml>
- [17] SimpleScreenRecorder, Synchronizer.cpp. <https://github.com/MaartenBaert/ssr/blob/HEAD/src/AV/Output/Synchronizer.cpp>
- [18] OBS Studio, libobs/obs-output.c. <https://github.com/obsproject/obs-studio/blob/HEAD/libobs/obs-output.c>
- [19] wl-screenrec README. <https://github.com/rosalyntg/wl-screenrec/blob/HEAD/README.md>
- [20] GNOME Shell, screencastService.js. <https://gitlab.gnome.org/GNOME/gnome-shell/-/blob/main/js/dbusServices/screencast/screencastService.js>
- [21] Repository metadata snapshot, collected 2026-12-22 (see REPOSITORIES.md for the endpoints). <https://docs.github.com/en/rest/repos/repos>
- [22] Qt D-Bus. <https://doc.qt.io/qt-6/qtdbus-index.html>
- [23] XCB project site. <https://xcb.freedesktop.org/>
- [24] PipeWire: Streams. <https://docs.pipewire.org/page_streams.html>
- [25] PulseAudio client API overview. <https://www.freedesktop.org/software/pulseaudio/doxygen/index.html>
- [26] PipeWire README. <https://gitlab.freedesktop.org/pipewire/pipewire/-/blob/master/README.md>
- [27] FFmpeg send/receive encoding API. <https://ffmpeg.org/doxygen/trunk/group__lavc__encdec.html>
- [28] GNOME Shell, js/ui/screenshot.js. <https://gitlab.gnome.org/GNOME/gnome-shell/-/blob/main/js/ui/screenshot.js>
- [29] zkde_screencast_unstable_v1 protocol. <https://invent.kde.org/libraries/plasma-wayland-protocols/-/blob/master/src/protocols/zkde-screencast-unstable-v1.xml>
- [30] wlr-screencopy-unstable-v1 protocol (deprecated). <https://gitlab.freedesktop.org/wlroots/wlr-protocols/-/blob/master/unstable/wlr-screencopy-unstable-v1.xml>
- [31] FFmpeg devices documentation (x11grab, kmsgrab). <https://ffmpeg.org/ffmpeg-devices.html>
- [32] Green Recorder README (archived). <https://github.com/mhsabbagh/green-recorder/blob/HEAD/README.md>
- [33] SimpleScreenRecorder, PageInput.cpp. <https://github.com/MaartenBaert/ssr/blob/HEAD/src/GUI/PageInput.cpp>
- [34] xdg-desktop-portal-xapp, xapp.portal. <https://github.com/linuxmint/xdg-desktop-portal-xapp/blob/HEAD/data/xapp.portal>
- [35] XDG Desktop Portal: ScreenCast. <https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.ScreenCast.html>
- [36] Flameshot v15.0.0 release notes. <https://github.com/flameshot-org/flameshot/releases/tag/v15.0.0>
- [37] Kooha README. <https://github.com/SeaDve/Kooha/blob/HEAD/README.md>
- [38] SimpleScreenRecorder 0.4.4, src/CMakeLists.txt. <https://github.com/MaartenBaert/ssr/blob/0.4.4/src/CMakeLists.txt>
