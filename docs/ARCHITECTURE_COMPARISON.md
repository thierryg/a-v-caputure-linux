# Architecture Comparison

Research date: 2026-12-22. The comparison covers applications whose source structure was inspected. A cell with `Not verified` was not examined closely enough.

## 1. Structure

| Application | Style | Backend abstraction | Capture and encoding separated | GUI and logic separated |
| --- | --- | --- | --- | --- |
| OBS Studio | Plugin-based around libobs | Sources registered by modules | Yes: sources, encoders, outputs | Yes: library and front end |
| KDE Spectacle | Modular | Image and video platform classes with null versions | Delegated to KPipeWire | Yes: platforms and Gui directories |
| Ksnip | Modular | Grabber classes and a factory | Not applicable | Yes: backend and gui directories |
| Flameshot | Modular | One class with internal branches | Not applicable | Partly: the grabber also builds monitor previews |
| gscreenshot | Modular | Wrappers around external tools | Not applicable | Yes: CLI and GUI front ends |
| xfce4-screenshooter | Modular library | X11 and Wayland files behind one API | Not applicable | Yes: `lib` and `src` |
| SimpleScreenRecorder | Modular | Input classes behind source and sink interfaces | Yes: input, synchronizer, encoder | Partly: pages own the setup |
| Kooha | Modular | Portal only | GStreamer elements | Yes: pipeline module |
| vokoscreenNG | Modular by directory | Two main windows, X11 and Wayland | GStreamer elements | Weak: the main window builds pipeline strings |
| wf-recorder | Small program | One protocol | Frame writer class | No GUI |
| GPU Screen Recorder | Program with plugins | Several capture methods | Not verified | Yes: separate UI programs |

Evidence: OBS Studio [1][2], Spectacle [3][4], Ksnip [5], Flameshot [6], gscreenshot [7], xfce4-screenshooter [8], SimpleScreenRecorder [9], Kooha [10], vokoscreenNG [11][12], wf-recorder [13], GPU Screen Recorder [14].

## 2. Runtime behavior

| Application | Threading | Resource ownership | Error handling | Configuration |
| --- | --- | --- | --- | --- |
| OBS Studio | Graphics, video, and audio threads | C with explicit create and destroy | Log and return codes | Profiles and property sheets |
| KDE Spectacle | Not verified | Smart pointers for platforms | Signals such as `recordingFailed` | KConfig XT |
| Flameshot | Not verified | Qt parent ownership | Explicit portal status values | INI file |
| SimpleScreenRecorder | Input threads plus a synchronizer thread | RAII wrappers, `unique_ptr` | Atomic error flag read by the GUI | Settings file |
| Kooha | GStreamer threads | Rust ownership | `Result` with context | GSettings and YAML profiles |
| GNOME Shell screencast | GStreamer threads, separate service | JavaScript garbage collection | Next pipeline on failure, blocklist after a crash | Fixed list |

Evidence: [1][15][3][16][17][6][9][18][10][19][20].

## 3. Extensibility and testability

| Application | Extension points | Tests found |
| --- | --- | --- |
| OBS Studio | Sources, outputs, encoders, services | cmocka unit tests, optional [21] |
| KDE Spectacle | New platform classes; environment variable to force one | `tests` directory; content not verified |
| Ksnip | New grabbers; OCR plugin | `tests` directory; content not verified |
| gscreenshot | New screenshooter and selector wrappers | pytest declared [22] |
| GPU Screen Recorder | Rendering plugin interface [14] | Not verified |
| Others | Limited | Not verified |

Spectacle can force an image or video platform, including the null platform, through an environment variable meant for tests [3]. This is a cheap way to test the user interface without a screen.

## 4. Best approaches

### 4.1 Separation in OBS Studio

libobs defines four plugin object types: sources, outputs, encoders, and services [1]. Raw frames enter a queue with a fixed maximum size. A separate thread takes them out, and encoded packets reach the outputs in timestamp order [1].

```mermaid
flowchart LR
    S1[Video sources] --> G[Graphics thread]
    G --> Q[Bounded frame queue]
    Q --> V[Video thread and encoder]
    S2[Audio sources] --> A[Audio thread and encoder]
    V --> I[Interleave by timestamp]
    A --> I
    I --> O[Outputs: file or stream]
```

When the encoder is late, OBS Studio repeats the last frame instead of growing the queue [1]. Memory use stays bounded.

### 4.2 Synchronization in SimpleScreenRecorder

One class receives video frames and audio samples with timestamps. It filters audio timestamps, measures the drift between sample count and elapsed time, and corrects it by resampling through a PI controller. If the error exceeds 50 ms, it inserts silence [23].

### 4.3 Platform selection in Spectacle

A loader tests availability, prefers the native compositor interface, uses XCB only in a real X11 session, and otherwise returns a null platform [3].

```mermaid
classDiagram
    class ImagePlatform {
        <<interface>>
        +supportedGrabModes()
        +doGrab()
    }
    class ImagePlatformKWin
    class ImagePlatformXcb
    class ImagePlatformNull
    class PlatformLoader {
        +loadImagePlatform()
    }
    ImagePlatform <|-- ImagePlatformKWin
    ImagePlatform <|-- ImagePlatformXcb
    ImagePlatform <|-- ImagePlatformNull
    PlatformLoader ..> ImagePlatform
```

The diagram simplifies the source. Method names are indicative.

### 4.4 Encoder fallback in GNOME Shell

The recorder tries an ordered list of pipelines, from hardware H.264 to software codecs. Before starting one, it writes the name to a blocklist file. If the process crashes, that pipeline is skipped next time [20].

### 4.5 Explicit portal failures in Flameshot

Flameshot distinguishes an unavailable portal from other failures, reports the likely missing backend, and falls back to X11 only when the session is not Wayland [6].

## 5. Recurring weaknesses

| Weakness | Example | Effect |
| --- | --- | --- |
| Dependence on one private or deprecated interface | wf-recorder and `wlr-screencopy` [24][25] | Breaks when the desktop changes |
| Direct use of the GNOME Shell D-Bus API | Green Recorder [26] | The API is now restricted [27] |
| Duplicated user interfaces for X11 and Wayland | vokoscreenNG [12] | Features diverge |
| User must know internal identifiers | PipeWire source field in SimpleScreenRecorder [28] | Poor usability |
| Audio and video recorded apart and merged later | Green Recorder [26] | No common clock |
| Single maintainer | Ksnip asks for co-maintainers [29] | Continuity risk |

## 6. Design patterns observed

| Pattern | Where | Use in this project |
| --- | --- | --- |
| Factory | Ksnip, Spectacle | Select the capture backend |
| Null object | Spectacle | Unsupported sessions and tests |
| Strategy | GNOME pipeline list, Kooha profiles | Encoder choice |
| Producer and consumer | OBS Studio | Capture and encoding threads |
| Plugin | OBS Studio, GPU Screen Recorder | Not needed at first |
| Observer | Qt signals in Spectacle | State changes to the GUI |

## 7. What to avoid

1. A shared main window that builds encoder pipelines.
2. Unbounded frame queues.
3. Blocking D-Bus calls in the GUI thread.
4. Detection by desktop name when a capability query exists.
5. Pipelines written as strings without validation.
6. A stable plugin ABI before the internal interfaces are stable.

This section is **analysis**.

## 8. Opportunities

- One capability model for X11 and Wayland, so that the GUI shows only what works.
- Diagnostics that name the missing portal backend.
- The same session engine for the GUI and the command line.
- Synthetic sources that make the whole recording path testable without a display server.

## 9. Resulting shape

```mermaid
flowchart TB
    UI[Qt GUI] --> CTRL[Session controller]
    CLI[Command line] --> CTRL
    CTRL --> CAP[Capture backend interface]
    CTRL --> ENC[Encoder and muxer]
    CTRL --> AUD[Audio source]
    CAP --> X[XCB backend]
    CAP --> P[Portal and PipeWire backend]
    CAP --> T[Synthetic test backend]
    CAP --> Q[Bounded queue]
    AUD --> Q
    Q --> ENC
```

[Architecture](ARCHITECTURE.md) and [ADR-0001](adr/ADR-0001-capture-backend-architecture.md) contain the actual decisions. This diagram is only the outcome of the research.

## References

- [1] OBS Studio backend design. <https://docs.obsproject.com/backend-design>
- [2] OBS Studio, plugins/CMakeLists.txt. <https://github.com/obsproject/obs-studio/blob/HEAD/plugins/CMakeLists.txt>
- [3] KDE Spectacle, PlatformLoader.cpp. <https://invent.kde.org/plasma/spectacle/-/blob/master/src/Platforms/PlatformLoader.cpp>
- [4] KDE Spectacle, src/Gui directory. <https://invent.kde.org/plasma/spectacle/-/tree/master/src/Gui>
- [5] Ksnip, ImageGrabberFactory.cpp. <https://github.com/ksnip/ksnip/blob/HEAD/src/backend/imageGrabber/ImageGrabberFactory.cpp>
- [6] Flameshot, src/utils/screengrabber.cpp. <https://github.com/flameshot-org/flameshot/blob/HEAD/src/utils/screengrabber.cpp>
- [7] gscreenshot README. <https://github.com/thenaterhood/gscreenshot/blob/HEAD/README.md>
- [8] xfce4-screenshooter, lib directory. <https://gitlab.xfce.org/apps/xfce4-screenshooter/-/tree/master/lib>
- [9] SimpleScreenRecorder, Synchronizer.h. <https://github.com/MaartenBaert/ssr/blob/HEAD/src/AV/Output/Synchronizer.h>
- [10] Kooha, src/pipeline.rs. <https://github.com/SeaDve/Kooha/blob/HEAD/src/pipeline.rs>
- [11] vokoscreenNG, src/mainwindow.cpp. <https://github.com/vkohaupt/vokoscreenNG/blob/3.0/src/mainwindow.cpp>
- [12] vokoscreenNG, src/wayland directory. <https://github.com/vkohaupt/vokoscreenNG/tree/3.0/src/wayland>
- [13] wf-recorder, meson.build. <https://github.com/ammen99/wf-recorder/blob/HEAD/meson.build>
- [14] GPU Screen Recorder README. <https://git.dec05eba.com/gpu-screen-recorder/about/>
- [15] OBS Studio, libobs/obs-output.c. <https://github.com/obsproject/obs-studio/blob/HEAD/libobs/obs-output.c>
- [16] KDE Spectacle, VideoPlatformWayland.cpp. <https://invent.kde.org/plasma/spectacle/-/blob/master/src/Platforms/VideoPlatformWayland.cpp>
- [17] KDE Spectacle, spectacle.kcfg (settings). <https://invent.kde.org/plasma/spectacle/-/blob/master/src/Gui/SettingsDialog/spectacle.kcfg>
- [18] SimpleScreenRecorder, PipeWireInput.h. <https://github.com/MaartenBaert/ssr/blob/HEAD/src/AV/Input/PipeWireInput.h>
- [19] Kooha, profiles.yml. <https://github.com/SeaDve/Kooha/blob/HEAD/data/resources/profiles.yml>
- [20] GNOME Shell, screencastService.js. <https://gitlab.gnome.org/GNOME/gnome-shell/-/blob/main/js/dbusServices/screencast/screencastService.js>
- [21] OBS Studio, test/CMakeLists.txt. <https://github.com/obsproject/obs-studio/blob/HEAD/test/CMakeLists.txt>
- [22] gscreenshot, pyproject.toml. <https://github.com/thenaterhood/gscreenshot/blob/HEAD/pyproject.toml>
- [23] SimpleScreenRecorder, Synchronizer.cpp. <https://github.com/MaartenBaert/ssr/blob/HEAD/src/AV/Output/Synchronizer.cpp>
- [24] wf-recorder, src/main.cpp. <https://github.com/ammen99/wf-recorder/blob/HEAD/src/main.cpp>
- [25] wlr-screencopy-unstable-v1 protocol (deprecated). <https://gitlab.freedesktop.org/wlroots/wlr-protocols/-/blob/master/unstable/wlr-screencopy-unstable-v1.xml>
- [26] Green Recorder README (archived). <https://github.com/mhsabbagh/green-recorder/blob/HEAD/README.md>
- [27] GNOME Shell, js/ui/screenshot.js. <https://gitlab.gnome.org/GNOME/gnome-shell/-/blob/main/js/ui/screenshot.js>
- [28] SimpleScreenRecorder, PageInput.cpp. <https://github.com/MaartenBaert/ssr/blob/HEAD/src/GUI/PageInput.cpp>
- [29] Ksnip README. <https://github.com/ksnip/ksnip/blob/HEAD/README.md>
