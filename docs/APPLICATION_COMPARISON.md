# Application Comparison

Research date: 2026-12-22. The tables are split so that each one fits an A4 page. Full profiles with sources for each application are in the [ecosystem analysis](ECOSYSTEM_ANALYSIS.md).

## 1. Technology matrix

### 1.1 Language, GUI, build, and license

| Application | Language | GUI Framework | Build System | License |
| --- | --- | --- | --- | --- |
| Flameshot | C++ | Qt 6 | CMake | GPL-3.0 |
| KDE Spectacle | C++ | Qt 6, QML, KDE Frameworks 6 | CMake (C++23) | Several SPDX licenses (GPL and LGPL variants) |
| gnome-screenshot | C | GTK 3, libhandy | Meson | GNU General Public License v2.0 or later |
| GNOME Shell | JavaScript, C | Shell toolkit (St, Clutter) | Meson | GNU General Public License v2.0 or later |
| ScreenGrab | C++ | Qt 6 | CMake | GPL-2.0 |
| xfce4-screenshooter | C | GTK 3 | Meson | GNU General Public License v2.0 or later |
| Shutter | Perl | GTK 3 | Not verified | GPL-3.0 |
| Ksnip | C++ | Qt | CMake (C++17) | GPL-3.0 |
| HotShots | C++ | Qt 5 | qmake | GPL-2.0 |
| gscreenshot | Python | GTK (PyGObject) | setuptools | GPL-2.0 |
| scrot | C | None (CLI) | Autotools | MIT-feh (README) |
| maim | C++ | None (CLI) | CMake (C++17) | Not classified by the API |
| xwd | C | None (CLI) | Meson and Autotools | MIT Open Group variant |
| Satty | Rust | GTK 4, libadwaita (Relm4) | Cargo | MPL-2.0 |

| Application | Language | GUI Framework | Build System | License |
| --- | --- | --- | --- | --- |
| OBS Studio | C, C++ | Qt 6 | CMake | GPL-2.0 |
| Kooha | Rust | GTK 4, libadwaita | Meson with Cargo | GPL-3.0 |
| vokoscreenNG | C++ | Qt 6 (6.9 or later) | qmake (C++17) | GPL-2.0 |
| vokoscreen | Not reported by the API | Not verified | Not verified | Not reported by the API |
| SimpleScreenRecorder | C++ | Qt 4, 5 or 6 | CMake (C++11) | GPL-3.0 |
| wf-recorder | C++ | None (CLI) | Meson (C++17) | MIT |
| wl-screenrec | Rust | None (CLI) | Cargo | Apache-2.0 |
| GPU Screen Recorder | C | None (CLI); separate GTK and overlay front ends | Meson | GPL-3.0-only (README) |
| Wayfarer | Vala | GTK 4 | Meson | GPL-3.0-or-later (README) |
| Green Recorder | Python 2 | GTK 3 | setuptools | GPL-3.0 |
| Peek | Vala | GTK 3 | Meson | GPL-3.0 |
| recordMyDesktop | C | CLI; GTK and Qt front ends partly ported | Autotools | Not verified |
| Kazam | Python | GTK 3 | setuptools | GPL-3.0 |

License names come from the hosting API unless stated otherwise [1].

### 1.2 Capture, multimedia, and audio

| Application | Capture Backend | Multimedia Framework | Audio |
| --- | --- | --- | --- |
| Flameshot | XDG Screenshot portal first; direct X11 as option and fallback | None (stills only) | None |
| KDE Spectacle | KWin ScreenShot3 D-Bus API; XCB on X11; KWin screencast protocol for video | KPipeWire recording | System audio and microphone |
| gnome-screenshot | GNOME Shell and X11 backends | None (stills only) | None |
| GNOME Shell | Compositor-internal; private D-Bus services | GStreamer | Microphone; system audio not found in the inspected code |
| ScreenGrab | X11; wlr-screencopy on Wayland | None (stills only) | None |
| xfce4-screenshooter | X11; ext-image-copy-capture and wlr-screencopy on Wayland | None (stills only) | None |
| Shutter | X11; XDG Screenshot portal on Wayland | None (stills only) | None |
| Ksnip | X11, KDE, GNOME and portal image grabbers chosen by a factory | None (stills only) | None |
| HotShots | Not verified | None (stills only) | None |
| gscreenshot | Delegates to scrot, ImageMagick, grim, portal, PIL, imlib2 | None (stills only) | None |
| scrot | X11 through Imlib2, XComposite, XFixes, XRandR | None (stills only) | None |
| maim | X11: XComposite, XFixes, XRandR, XRender | None (stills only) | None |
| xwd | X11 window dump | None (stills only) | None |
| Satty | None: annotates an image made by another tool | None (stills only) | None |

| Application | Capture Backend | Multimedia Framework | Audio |
| --- | --- | --- | --- |
| OBS Studio | XSHM and XComposite on X11; ScreenCast portal with PipeWire on Wayland | libobs, FFmpeg, x264, vendor encoders | PulseAudio, ALSA, JACK plugins; multi-source mixer |
| Kooha | ScreenCast portal with PipeWire | GStreamer | Microphone, desktop audio, or both |
| vokoscreenNG | GStreamer ximagesrc on X11; portal with PipeWire on Wayland | GStreamer | Multiple sources through PulseAudio |
| vokoscreen | Not verified | Not verified | Not verified |
| SimpleScreenRecorder | X11 with MIT-SHM; OpenGL injection; V4L2; PipeWire in the development branch | FFmpeg | ALSA, PulseAudio, JACK |
| wf-recorder | wlr-screencopy, shared memory or DMA-BUF | FFmpeg | PulseAudio or PipeWire backend |
| wl-screenrec | ext-image-copy-capture or wlr-screencopy with DMA-BUF | FFmpeg | FFmpeg capture devices |
| GPU Screen Recorder | KMS helper, ScreenCast portal, X11 window capture, NvFBC | FFmpeg | Device and per-application audio; Opus, AAC, MP3 |
| Wayfarer | ScreenCast portal with PipeWire; X11 deprecated | GStreamer | Opus or MP3 through PulseAudio API |
| Green Recorder | GNOME Shell D-Bus screencast on Wayland; FFmpeg on X11 | FFmpeg | Selectable input |
| Peek | X11; GNOME Shell recorder under XWayland | FFmpeg, GStreamer, gifski | None (silent by design) |
| recordMyDesktop | X11 with shared memory and XDamage | libogg, libvorbis, libtheora | ALSA, JACK |
| Kazam | GStreamer ximagesrc | GStreamer | PulseAudio inputs and monitors |

### 1.3 Display servers and repository

"Yes" in the capture columns means that at least one mode was confirmed in the inspected sources.

| Application | Image Capture | Video Recording | Wayland | X11 | Git Repository |
| --- | --- | --- | --- | --- | --- |
| Flameshot | Yes | No | Yes, portal; README labels GNOME and Plasma Wayland support experimental | Yes | <https://github.com/flameshot-org/flameshot> |
| KDE Spectacle | Yes | Yes | Yes, on KWin only | Screenshots only | <https://invent.kde.org/plasma/spectacle> |
| gnome-screenshot | Yes | No | Only through the GNOME Shell backend; today's Shell restricts callers | Yes (optional build feature) | <https://gitlab.gnome.org/Archive/gnome-screenshot> |
| GNOME Shell | Yes | Yes | Yes, GNOME only | No (Mutter dropped its X11 backend in 50) | <https://gitlab.gnome.org/GNOME/gnome-shell> |
| ScreenGrab | Yes | No | Compositors with wlr-screencopy only | Yes | <https://github.com/lxqt/screengrab> |
| xfce4-screenshooter | Yes | No | Yes on compositors with those protocols; no active window | Yes | <https://gitlab.xfce.org/apps/xfce4-screenshooter> |
| Shutter | Yes | No | Limited, stated by the application itself | Yes | <https://github.com/shutter-project/shutter> |
| Ksnip | Yes | No | Yes; feature set differs by compositor | Yes | <https://github.com/ksnip/ksnip> |
| HotShots | Not verified | No | Unknown | Yes (Qt X11 Extras) | <https://github.com/obiwankennedy/HotShots> |
| gscreenshot | Yes | No | Yes, through helper tools or portal | Yes | <https://github.com/thenaterhood/gscreenshot> |
| scrot | Yes | No | No | Yes | <https://github.com/resurrecting-open-source-projects/scrot> |
| maim | Yes | No | No | Yes | <https://github.com/naelstrof/maim> |
| xwd | Yes | No | No | Yes | <https://gitlab.freedesktop.org/xorg/app/xwd> |
| Satty | No | No | Yes | Unknown | <https://github.com/Satty-org/Satty> |

| Application | Image Capture | Video Recording | Wayland | X11 | Git Repository |
| --- | --- | --- | --- | --- | --- |
| OBS Studio | Not verified | Yes | Yes, portal | Yes | <https://github.com/obsproject/obs-studio> |
| Kooha | No | Yes | Yes, portal | Portal-dependent; not verified | <https://github.com/SeaDve/Kooha> |
| vokoscreenNG | Not verified | Yes | Yes, separate Wayland main window | Yes | <https://github.com/vkohaupt/vokoscreenNG> |
| vokoscreen | Not verified | Not verified | Not verified | Not verified | <https://github.com/vkohaupt/vokoscreen> |
| SimpleScreenRecorder | No | Yes | Development branch only; user must type the PipeWire source | Yes | <https://github.com/MaartenBaert/ssr> |
| wf-recorder | No | Yes | Compositors with wlr-screencopy | No | <https://github.com/ammen99/wf-recorder> |
| wl-screenrec | No | Yes | Compositors with those protocols | No | <https://github.com/rosalyntg/wl-screenrec> |
| GPU Screen Recorder | Yes | Yes | Yes | Yes | <https://git.dec05eba.com/gpu-screen-recorder/> |
| Wayfarer | No | Yes | Yes, portal; wlroots desktops "may work" | Deprecated | <https://codeberg.org/stronnag/wayfarer> |
| Green Recorder | No | Yes | GNOME only (historical) | Yes | <https://github.com/mhsabbagh/green-recorder> |
| Peek | No | Yes | GNOME through XWayland only | Yes | <https://github.com/phw/peek> |
| recordMyDesktop | No | Yes | No | Yes | <https://github.com/Enselic/recordmydesktop> |
| Kazam | Yes | Yes | Not verified | Yes | <https://github.com/niknah/kazam> |

## 2. Low-level components

These components are not applications, and they do not compete with one another. Each belongs to exactly one layer.

### 2.1 Display protocols

| Component | Role | Source |
| --- | --- | --- |
| X11 | Display protocol; Xlib and XCB are client libraries for it | [2] |
| Wayland | Display protocol; capture exists only as optional extensions or outside the protocol | [3] |

### 2.2 Capture APIs

| Component | Platform | What it captures | Status | Source |
| --- | --- | --- | --- | --- |
| MIT-SHM (XShm) | X11 | Drawable content into shared memory | Established | [4] |
| XComposite | X11 | Off-screen storage of a window | Established | [5] |
| XDamage | X11 | No pixels: reports changed areas | Established | [6] |
| XFixes | X11 | Cursor image and position | Established | [7] |
| wlr-screencopy-unstable-v1 | Wayland | Output content | Deprecated | [8] |
| ext-image-copy-capture-v1 | Wayland | Outputs and toplevels | Testing phase | [3] |
| KWin ScreenShot3 | KWin D-Bus | Area, window, screen, workspace | Private to authorized callers | [9][10] |

### 2.3 Integration, transport, and encoding

| Component | Layer | Role | Source |
| --- | --- | --- | --- |
| XDG Desktop Portal | Integration framework | User consent and session setup | [11] |
| Portal backends | Integration framework | Desktop-specific implementation | [12] |
| PipeWire | Media transport | Streams video and audio between processes | [13] |
| FFmpeg (libav*) | Encoding and muxing | Compresses and writes audio and video | [14] |
| GStreamer | Pipeline framework | Connects sources, encoders, and muxers through plugins | [15] |
| slurp | Selection tool | Prints a region; captures nothing | [16] |
| wlroots | Compositor library | Implements capture protocols on the server side | [17] |

## 3. Feature matrix

| Value | Meaning |
| --- | --- |
| Fully supported | Confirmed in documentation or source |
| Partially supported | Confirmed with a limit, such as one display server only |
| Experimental | Marked experimental by the project, or found only in unreleased code |
| Unsupported | Outside the documented scope, or stated as unsupported |
| Desktop-dependent | Depends on the desktop or on helper tools |
| Unknown | Not verified |

### 3.1 Screenshots: screenshot tools

| Application | Full screen | Monitor | Window | Region | Delay | Cursor |
| --- | --- | --- | --- | --- | --- | --- |
| Flameshot | Fully supported | Fully supported | Unknown | Fully supported | Fully supported | Unknown |
| KDE Spectacle | Fully supported | Fully supported | Fully supported | Fully supported | Fully supported | Fully supported |
| gnome-screenshot | Fully supported | Unknown | Fully supported | Fully supported | Fully supported | Fully supported |
| GNOME Shell | Unknown | Fully supported | Fully supported | Fully supported | Unknown | Fully supported |
| ScreenGrab | Fully supported | Unknown | Partially supported | Fully supported | Fully supported | Unknown |
| xfce4-screenshooter | Fully supported | Unknown | Partially supported | Fully supported | Fully supported | Fully supported |
| Shutter | Fully supported | Fully supported | Fully supported | Fully supported | Fully supported | Unknown |
| Ksnip | Fully supported | Fully supported | Fully supported | Fully supported | Fully supported | Fully supported |
| HotShots | Unknown | Unknown | Unknown | Unknown | Unknown | Unknown |
| gscreenshot | Fully supported | Unknown | Fully supported | Fully supported | Fully supported | Fully supported |
| scrot | Fully supported | Fully supported | Fully supported | Fully supported | Fully supported | Fully supported |
| maim | Fully supported | Unknown | Fully supported | Fully supported | Unknown | Fully supported |
| xwd | Fully supported | Unknown | Fully supported | Unsupported | Unknown | Unknown |
| Satty | Unsupported | Unsupported | Unsupported | Unsupported | Unsupported | Unsupported |

### 3.2 Screenshots: recorders

| Application | Full screen | Monitor | Window | Region | Delay | Cursor |
| --- | --- | --- | --- | --- | --- | --- |
| OBS Studio | Unknown | Unknown | Unknown | Unknown | Unknown | Unknown |
| Kooha | Unsupported | Unsupported | Unsupported | Unsupported | Unsupported | Unsupported |
| vokoscreenNG | Unknown | Unknown | Unknown | Unknown | Unknown | Unknown |
| vokoscreen | Unknown | Unknown | Unknown | Unknown | Unknown | Unknown |
| SimpleScreenRecorder | Unsupported | Unsupported | Unsupported | Unsupported | Unsupported | Unsupported |
| wf-recorder | Unsupported | Unsupported | Unsupported | Unsupported | Unsupported | Unsupported |
| wl-screenrec | Unsupported | Unsupported | Unsupported | Unsupported | Unsupported | Unsupported |
| GPU Screen Recorder | Fully supported | Unknown | Unknown | Unknown | Unknown | Unknown |
| Wayfarer | Unsupported | Unsupported | Unsupported | Unsupported | Unsupported | Unsupported |
| Green Recorder | Unsupported | Unsupported | Unsupported | Unsupported | Unsupported | Unsupported |
| Peek | Unsupported | Unsupported | Unsupported | Unsupported | Unsupported | Unsupported |
| recordMyDesktop | Unsupported | Unsupported | Unsupported | Unsupported | Unsupported | Unsupported |
| Kazam | Unknown | Unknown | Fully supported | Unknown | Unknown | Unknown |

### 3.3 Recording

The screenshot tools offer no recording, except for the two desktop-integrated tools. The GNOME Shell interface disables its window button while recording is selected [18].

| Application | Full screen | Monitor | Window | Region | Countdown | Cursor |
| --- | --- | --- | --- | --- | --- | --- |
| KDE Spectacle | Unknown | Fully supported | Fully supported | Fully supported | Unknown | Fully supported |
| GNOME Shell | Unknown | Fully supported | Unsupported | Fully supported | Unknown | Fully supported |

| Application | Full screen | Monitor | Window | Region | Countdown | Cursor |
| --- | --- | --- | --- | --- | --- | --- |
| OBS Studio | Unknown | Fully supported | Fully supported | Partially supported | Unknown | Fully supported |
| Kooha | Unknown | Fully supported | Experimental | Fully supported | Partially supported | Fully supported |
| vokoscreenNG | Fully supported | Unknown | Fully supported | Fully supported | Fully supported | Unknown |
| vokoscreen | Unknown | Unknown | Unknown | Unknown | Unknown | Unknown |
| SimpleScreenRecorder | Fully supported | Unknown | Unknown | Fully supported | Unknown | Fully supported |
| wf-recorder | Unknown | Fully supported | Unknown | Fully supported | Unknown | Unknown |
| wl-screenrec | Unknown | Fully supported | Unknown | Fully supported | Unknown | Fully supported |
| GPU Screen Recorder | Fully supported | Fully supported | Fully supported | Unknown | Unknown | Unknown |
| Wayfarer | Fully supported | Fully supported | Unsupported | Fully supported | Partially supported | Unknown |
| Green Recorder | Fully supported | Unknown | Unknown | Unknown | Unknown | Unknown |
| Peek | Unsupported | Unsupported | Unsupported | Fully supported | Unknown | Unknown |
| recordMyDesktop | Fully supported | Unknown | Fully supported | Fully supported | Partially supported | Fully supported |
| Kazam | Fully supported | Unknown | Unknown | Fully supported | Fully supported | Unknown |

### 3.4 Audio and click visualization

| Application | Microphone | System audio | Multiple audio sources | Click visualization |
| --- | --- | --- | --- | --- |
| KDE Spectacle | Fully supported | Fully supported | Partially supported | Unknown |
| GNOME Shell | Fully supported | Unknown | Unknown | Unknown |

| Application | Microphone | System audio | Multiple audio sources | Click visualization |
| --- | --- | --- | --- | --- |
| OBS Studio | Fully supported | Fully supported | Fully supported | Unknown |
| Kooha | Fully supported | Fully supported | Partially supported | Unknown |
| vokoscreenNG | Fully supported | Unknown | Fully supported | Fully supported |
| vokoscreen | Unknown | Unknown | Unknown | Unknown |
| SimpleScreenRecorder | Fully supported | Unknown | Unknown | Unknown |
| wf-recorder | Fully supported | Partially supported | Unknown | Unknown |
| wl-screenrec | Fully supported | Fully supported | Unknown | Unknown |
| GPU Screen Recorder | Fully supported | Fully supported | Unknown | Unknown |
| Wayfarer | Fully supported | Unknown | Unknown | Unknown |
| Green Recorder | Fully supported | Unknown | Unknown | Unknown |
| Peek | Unsupported | Unsupported | Unsupported | Unsupported |
| recordMyDesktop | Fully supported | Unknown | Unknown | Unknown |
| Kazam | Fully supported | Fully supported | Unknown | Unknown |

"Partially supported" for multiple sources means one microphone plus one system audio source.

### 3.5 Output options: screenshot tools

| Application | Annotation | Clipboard | Image format choice | Video format choice | Codec choice |
| --- | --- | --- | --- | --- | --- |
| Flameshot | Fully supported | Fully supported | Unknown | Unsupported | Unsupported |
| KDE Spectacle | Fully supported | Fully supported | Fully supported | Fully supported | Partially supported |
| gnome-screenshot | Unsupported | Fully supported | Unknown | Unsupported | Unsupported |
| GNOME Shell | Unknown | Fully supported | Unsupported | Partially supported | Unsupported |
| ScreenGrab | Unsupported | Unknown | Partially supported | Unsupported | Unsupported |
| xfce4-screenshooter | Unsupported | Fully supported | Fully supported | Unsupported | Unsupported |
| Shutter | Fully supported | Unknown | Unknown | Unsupported | Unsupported |
| Ksnip | Fully supported | Unknown | Unknown | Unsupported | Unsupported |
| HotShots | Fully supported | Unknown | Unknown | Unsupported | Unsupported |
| gscreenshot | Unsupported | Fully supported | Fully supported | Unsupported | Unsupported |
| scrot | Unsupported | Unknown | Fully supported | Unsupported | Unsupported |
| maim | Unsupported | Partially supported | Fully supported | Unsupported | Unsupported |
| xwd | Unsupported | Unsupported | Unsupported | Unsupported | Unsupported |
| Satty | Fully supported | Unknown | Unknown | Unsupported | Unsupported |

### 3.6 Output options: recorders

| Application | Annotation | Clipboard | Image format choice | Video format choice | Codec choice |
| --- | --- | --- | --- | --- | --- |
| OBS Studio | Unsupported | Unknown | Unknown | Fully supported | Fully supported |
| Kooha | Unsupported | Unknown | Unsupported | Fully supported | Partially supported |
| vokoscreenNG | Unsupported | Unknown | Unsupported | Fully supported | Fully supported |
| vokoscreen | Unknown | Unknown | Unknown | Unknown | Unknown |
| SimpleScreenRecorder | Unsupported | Unsupported | Unsupported | Fully supported | Fully supported |
| wf-recorder | Unsupported | Unsupported | Unsupported | Fully supported | Fully supported |
| wl-screenrec | Unsupported | Unsupported | Unsupported | Fully supported | Fully supported |
| GPU Screen Recorder | Unsupported | Unsupported | Partially supported | Fully supported | Fully supported |
| Wayfarer | Unsupported | Unsupported | Unsupported | Fully supported | Fully supported |
| Green Recorder | Unsupported | Unsupported | Unsupported | Fully supported | Unknown |
| Peek | Unsupported | Unsupported | Unsupported | Fully supported | Unknown |
| recordMyDesktop | Unsupported | Unsupported | Unsupported | Unsupported | Unsupported |
| Kazam | Unsupported | Unknown | Unsupported | Fully supported | Fully supported |

### 3.7 Encoding control and CLI

| Application | Bitrate control | Frame rate control | Hardware encoding | CLI |
| --- | --- | --- | --- | --- |
| Flameshot | Unsupported | Unsupported | Unsupported | Fully supported |
| KDE Spectacle | Unknown | Unknown | Partially supported | Fully supported |
| gnome-screenshot | Unsupported | Unsupported | Unsupported | Fully supported |
| GNOME Shell | Unsupported | Unknown | Fully supported | Unsupported |
| ScreenGrab | Unsupported | Unsupported | Unsupported | Fully supported |
| xfce4-screenshooter | Unsupported | Unsupported | Unsupported | Fully supported |
| Shutter | Unsupported | Unsupported | Unsupported | Unknown |
| Ksnip | Unsupported | Unsupported | Unsupported | Fully supported |
| HotShots | Unsupported | Unsupported | Unsupported | Unknown |
| gscreenshot | Unsupported | Unsupported | Unsupported | Fully supported |
| scrot | Unsupported | Unsupported | Unsupported | Fully supported |
| maim | Unsupported | Unsupported | Unsupported | Fully supported |
| xwd | Unsupported | Unsupported | Unsupported | Fully supported |
| Satty | Unsupported | Unsupported | Unsupported | Fully supported |

| Application | Bitrate control | Frame rate control | Hardware encoding | CLI |
| --- | --- | --- | --- | --- |
| OBS Studio | Fully supported | Fully supported | Fully supported | Partially supported |
| Kooha | Unknown | Fully supported | Experimental | Unknown |
| vokoscreenNG | Unknown | Fully supported | Unknown | Unknown |
| vokoscreen | Unknown | Unknown | Unknown | Unknown |
| SimpleScreenRecorder | Unknown | Fully supported | Unknown | Partially supported |
| wf-recorder | Partially supported | Fully supported | Fully supported | Fully supported |
| wl-screenrec | Fully supported | Partially supported | Fully supported | Fully supported |
| GPU Screen Recorder | Fully supported | Fully supported | Fully supported | Fully supported |
| Wayfarer | Unknown | Unknown | Partially supported | Unknown |
| Green Recorder | Unknown | Unknown | Unknown | Unknown |
| Peek | Unknown | Unknown | Unknown | Unknown |
| recordMyDesktop | Fully supported | Fully supported | Unknown | Fully supported |
| Kazam | Unknown | Fully supported | Unknown | Unknown |

### 3.8 Desktop integration

| Application | Global shortcuts | Tray | Multi-monitor | Wayland | X11 |
| --- | --- | --- | --- | --- | --- |
| Flameshot | Desktop-dependent | Desktop-dependent | Fully supported | Experimental | Fully supported |
| KDE Spectacle | Desktop-dependent | Unknown | Fully supported | Desktop-dependent | Partially supported |
| gnome-screenshot | Unknown | Unknown | Unknown | Partially supported | Fully supported |
| GNOME Shell | Fully supported | Unknown | Unknown | Fully supported | Unsupported |
| ScreenGrab | Partially supported | Fully supported | Unknown | Partially supported | Fully supported |
| xfce4-screenshooter | Unknown | Unknown | Unknown | Partially supported | Fully supported |
| Shutter | Unknown | Unknown | Fully supported | Partially supported | Fully supported |
| Ksnip | Partially supported | Unknown | Fully supported | Partially supported | Fully supported |
| HotShots | Unknown | Unknown | Unknown | Unknown | Fully supported |
| gscreenshot | Unknown | Unknown | Unknown | Desktop-dependent | Fully supported |
| scrot | Unsupported | Unsupported | Fully supported | Unsupported | Fully supported |
| maim | Unsupported | Unsupported | Unknown | Unsupported | Fully supported |
| xwd | Unsupported | Unsupported | Unknown | Unsupported | Fully supported |
| Satty | Unsupported | Unknown | Unknown | Fully supported | Unknown |

| Application | Global shortcuts | Tray | Multi-monitor | Wayland | X11 |
| --- | --- | --- | --- | --- | --- |
| OBS Studio | Partially supported | Fully supported | Unknown | Fully supported | Fully supported |
| Kooha | Unknown | Unknown | Experimental | Fully supported | Unknown |
| vokoscreenNG | Partially supported | Fully supported | Unknown | Fully supported | Fully supported |
| vokoscreen | Unknown | Unknown | Unknown | Unknown | Unknown |
| SimpleScreenRecorder | Partially supported | Fully supported | Unknown | Experimental | Fully supported |
| wf-recorder | Unsupported | Unsupported | Partially supported | Partially supported | Unsupported |
| wl-screenrec | Unsupported | Unsupported | Partially supported | Partially supported | Unsupported |
| GPU Screen Recorder | Unknown | Unknown | Partially supported | Fully supported | Fully supported |
| Wayfarer | Unknown | Unknown | Fully supported | Partially supported | Partially supported |
| Green Recorder | Unknown | Fully supported | Unknown | Partially supported | Fully supported |
| Peek | Unknown | Unknown | Unknown | Partially supported | Fully supported |
| recordMyDesktop | Partially supported | Unknown | Unknown | Unsupported | Fully supported |
| Kazam | Fully supported | Unknown | Unknown | Unknown | Fully supported |

## 4. Observations

- **Few tools combine detailed screenshots with detailed recording.** Spectacle covers both, but only on KWin [19]. GPU Screen Recorder covers both without a built-in GUI [20].
- **Window recording is weak on Wayland.** Kooha marks it experimental because of flickering, and Wayfarer does not offer it [21][22].
- **Click visualization is rare.** Among the recorders inspected, only vokoscreenNG documents it [23].
- **Unknown cells are common.** They reflect the limits of a source review. Test the application before relying on such a cell.

## References

- [1] Repository metadata snapshot, collected 2026-12-22 (see REPOSITORIES.md for the endpoints). <https://docs.github.com/en/rest/repos/repos>
- [2] XCB project site. <https://xcb.freedesktop.org/>
- [3] ext-image-copy-capture-v1 protocol. <https://gitlab.freedesktop.org/wayland/wayland-protocols/-/blob/main/staging/ext-image-copy-capture/ext-image-copy-capture-v1.xml>
- [4] MIT-SHM: The MIT Shared Memory Extension. <https://www.x.org/releases/current/doc/xextproto/shm.html>
- [5] X Composite extension protocol. <https://gitlab.freedesktop.org/xorg/proto/xorgproto/-/blob/master/compositeproto.txt>
- [6] X Damage extension protocol. <https://gitlab.freedesktop.org/xorg/proto/xorgproto/-/blob/master/damageproto.txt>
- [7] X Fixes extension protocol. <https://gitlab.freedesktop.org/xorg/proto/xorgproto/-/blob/master/fixesproto.txt>
- [8] wlr-screencopy-unstable-v1 protocol (deprecated). <https://gitlab.freedesktop.org/wlroots/wlr-protocols/-/blob/master/unstable/wlr-screencopy-unstable-v1.xml>
- [9] KDE Spectacle, ImagePlatformKWin.cpp. <https://invent.kde.org/plasma/spectacle/-/blob/master/src/Platforms/ImagePlatformKWin.cpp>
- [10] KDE Spectacle README. <https://invent.kde.org/plasma/spectacle/-/blob/master/README.md>
- [11] XDG Desktop Portal: ScreenCast. <https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.ScreenCast.html>
- [12] XDG Desktop Portal: portals.conf. <https://flatpak.github.io/xdg-desktop-portal/docs/portals.conf.html>
- [13] PipeWire README. <https://gitlab.freedesktop.org/pipewire/pipewire/-/blob/master/README.md>
- [14] FFmpeg send/receive encoding API. <https://ffmpeg.org/doxygen/trunk/group__lavc__encdec.html>
- [15] GStreamer licensing advisory. <https://gstreamer.freedesktop.org/documentation/frequently-asked-questions/licensing.html>
- [16] slurp README. <https://github.com/emersion/slurp/blob/HEAD/README.md>
- [17] wlroots README. <https://gitlab.freedesktop.org/wlroots/wlroots/-/blob/master/README.md>
- [18] GNOME Shell, js/ui/screenshot.js. <https://gitlab.gnome.org/GNOME/gnome-shell/-/blob/main/js/ui/screenshot.js>
- [19] KDE Spectacle, PlatformLoader.cpp. <https://invent.kde.org/plasma/spectacle/-/blob/master/src/Platforms/PlatformLoader.cpp>
- [20] GPU Screen Recorder README. <https://git.dec05eba.com/gpu-screen-recorder/about/>
- [21] Kooha README. <https://github.com/SeaDve/Kooha/blob/HEAD/README.md>
- [22] Wayfarer, active Codeberg repository. <https://codeberg.org/stronnag/wayfarer>
- [23] vokoscreenNG README. <https://github.com/vkohaupt/vokoscreenNG#readme>
