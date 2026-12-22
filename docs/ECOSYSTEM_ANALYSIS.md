# Linux Screen Capture Ecosystem Analysis

| Item | Value |
| --- | --- |
| Research date | 2026-12-22 |
| Scope | 27 applications, plus protocols, libraries, and portal backends |
| Method | [Research methodology](references/RESEARCH_METHODOLOGY.md) |
| Raw data | [Repository table](references/REPOSITORIES.md) |

## 1. How to read this document

- Every fact comes from a source fetched on the research date. Numbers in brackets point to the list at the end.
- `Not verified` means the source was not fetched or did not answer the question. `Unknown` has the same meaning in the feature matrices.
- "None found" means that the inspected files show no sign of the feature. It is not proof that the feature is absent.
- Sources were read, not executed. No application was installed or tested.
- Paragraphs that start with **Analysis** are the author's reasoning, not sourced facts.

## 2. Main findings

1. **X11 login sessions are leaving the two largest desktops.** Mutter, the GNOME compositor, disabled its X11 backend by default in the 49 cycle and dropped it in 50.alpha [1]. KDE announced that Plasma 6.8 is Wayland-exclusive, with the Plasma X11 session supported into early 2027 [2]. X11 applications continue to run through Xwayland [2].
2. **The portal is the only capture interface that both GNOME and KDE offer to ordinary applications.** GNOME Shell accepts screenshot D-Bus calls only from its settings daemon and from its portal backend [3]. The KDE screencast protocol states that regular clients must not use it [4].
3. **Portal coverage is not uniform.** The backend for Cinnamon, MATE, and Xfce advertises Screenshot but not ScreenCast [5]. The LXQt backend advertises neither [6].
4. **The wlroots protocol used by many tools is deprecated.** `wlr-screencopy` now tells developers to use `ext-image-copy-capture-v1` [7]. wlroots implements the new protocol since 0.19.0 [8].
5. **The Screenshot portal gained explicit targets.** Version 3 adds screen, window, area, and active window [9]. Version 2, shipped in xdg-desktop-portal 1.18.4, has only the `interactive` hint [10].
6. **Several well-known tools are no longer maintained:** gnome-screenshot, Peek, Green Recorder, vokoscreen, and HotShots. Section 6 lists them.

## 3. Layers of the ecosystem

The layers below are often confused. A display protocol is not a capture API, and a media transport is not an encoder.

```mermaid
flowchart TB
    A[Applications] --> B[Integration framework: XDG Desktop Portal]
    A --> C[Capture APIs: MIT-SHM, XComposite, ext-image-copy-capture]
    B --> D[Compositor: Mutter, KWin, wlroots]
    C --> E[Display protocols: X11 and Wayland]
    D --> E
    D --> F[Media transport: PipeWire]
    F --> A
    A --> G[Encoding libraries: FFmpeg, GStreamer plugins, image codecs]
    G --> H[Files]
```

| Layer | Purpose | Examples |
| --- | --- | --- |
| Display protocol | Talks to the display server | X11, Wayland |
| Capture API | Copies pixels | MIT-SHM, XComposite, ext-image-copy-capture-v1 |
| Integration framework | Asks the user for permission | XDG Desktop Portal and its backends |
| Media transport | Moves frames and audio between processes | PipeWire |
| Encoding library | Compresses and writes files | FFmpeg, libpng, libwebp |

[Capture tools and libraries](CAPTURE_TOOLS_AND_LIBRARIES.md) describes each layer.

## 4. Families of applications

| Family | How it captures | Examples | Consequence |
| --- | --- | --- | --- |
| Compositor-integrated | Private interfaces | GNOME Shell, Spectacle | Best integration, one desktop only |
| Portal clients | XDG Desktop Portal and PipeWire | OBS Studio, Kooha, Wayfarer | Works on several desktops, needs user consent |
| wlroots protocol clients | Direct Wayland extension | grim, wf-recorder, wl-screenrec | Fast and scriptable; fails where the protocol is absent |
| X11 clients | Core X11 and extensions | scrot, maim, SimpleScreenRecorder | Unrestricted access inside an X11 session |
| Multi-backend | Factory or runtime detection | Ksnip, gscreenshot, Flameshot | Broad reach, more states to test |

Sources: GNOME Shell [3], Spectacle [11], OBS Studio [12], Kooha [13], grim [14], wf-recorder [15], maim [16], Ksnip [17], gscreenshot [18], Flameshot [19].

## 5. Trends

- **Portal first, even on X11.** Flameshot 15 tries the Screenshot portal first and falls back to native X11 capture when no portal is available [19][20].
- **DMA-BUF as the fast path.** OBS Studio, wf-recorder, and wl-screenrec all have DMA-BUF code paths [21][22][23].
- **Audio in desktop tools.** Plasma 6.8 adds system audio and microphone recording to Spectacle [24]. GNOME Shell's screencast service contains microphone support [25].
- **Fragmented MP4.** GNOME Shell and Kooha configure `mp4mux` with fragments of 500 ms [25][26]. **Analysis:** fragments limit the loss when a recorder crashes, because the file does not depend on one final index.

## 6. Maintenance status

| Application | Latest release or tag | Last commit | Archived | Status |
| --- | --- | --- | --- | --- |
| Flameshot | v15.0.0 (release, 2026-12-16) | 2026-12-19 | No | Active |
| KDE Spectacle | v6.8.4 (tag, 2026-12-01) | 2026-12-22 | Not reported by the API | Active |
| gnome-screenshot | 41.0 (tag, 2021-11-14) | 2025-12-24 | Not reported by the API | Unmaintained (README) |
| GNOME Shell | 50.7 (tag, 2026-12-04); newest stable tag 51.2 (2026-11-27) | 2026-12-21 | Not reported by the API | Active |
| ScreenGrab | 3.3.0 (release, 2026-11-04) | 2026-12-22 | No | Active |
| xfce4-screenshooter | xfce4-screenshooter-1.11.4 (tag, 2026-12-03) | 2026-12-22 | Not reported by the API | Active |
| Shutter | v0.99.7 (release, 2026-05-11) | 2026-08-25 | No | Maintenance mode (FAQ) |
| Ksnip | v1.10.1 (release, 2023-03-15) | 2026-12-22 | No | Active commits; seeking co-maintainers |
| HotShots | None published on the host | 2021-03-11 | No | Dormant since 2021 |
| gscreenshot | v3.11.1 (release, 2026-04-21) | 2026-12-17 | No | Active |
| scrot | 2.0.0 (release, 2026-03-17) | 2026-10-16 | No | Active |
| maim | v5.8.2 (release, 2026-06-19) | 2026-05-28 | No | Active |
| xwd | xwd-1.0.10 (tag, 2026-07-11) | 2026-07-11 | Not reported by the API | Active |
| Satty | v0.23.1 (release, 2026-12-21) | 2026-12-21 | No | Active |

| Application | Latest release or tag | Last commit | Archived | Status |
| --- | --- | --- | --- | --- |
| OBS Studio | 33.0.3 (release, 2026-11-22) | 2026-12-18 | No | Active |
| Kooha | v2.3.2 (release, 2026-06-05) | 2026-12-17 | No | Active |
| vokoscreenNG | 4.11.0 (release, 2026-10-02) | 2026-12-21 | No | Active |
| vokoscreen | None published on the host | 2021-01-17 | No | Superseded by vokoscreenNG |
| SimpleScreenRecorder | 0.4.4 (tag, 2021-05-24) | 2026-08-14 | No | Active commits; no tag since 2021 |
| wf-recorder | v0.6.0 (release, 2025-10-17) | 2026-12-19 | No | Active |
| wl-screenrec | v0.3.3 (release, 2026-12-12) | 2026-12-12 | No | Active |
| GPU Screen Recorder | 6.2.4 in meson.build; date not verified | Not verified (page behind an anti-bot challenge) | Not verified | Active according to its README content; dates not verified |
| Wayfarer | 1.4.0 (tag, 2025-10-09) | 2026-03-01 | No on Codeberg; the GitHub copy is archived | Low activity in 2026, on Codeberg |
| Green Recorder | 3.2.2 (release, 2019-03-17) | 2019-08-03 | Yes | Archived |
| Peek | 1.5.1 (release, 2020-02-19) | 2025-09-24 | Yes | Deprecated and archived |
| recordMyDesktop | v0.4.0 (release, 2021-04-05) | 2023-05-09 | No | Dormant since 2023 |
| Kazam | v1.4.4 (tag, 2021-03-19) | 2025-01-02 | No | Fork examined; last commit 2025-01-02 |

Release data comes from the metadata snapshot [27]. For projects hosted on GitLab, the snapshot shows the most recently updated tag, which can belong to an older stable branch.

## 7. Screenshot application profiles

### Flameshot

Sources: [28][19][29][20] and repository metadata [27].

| Attribute | Value |
| --- | --- |
| Official site | <https://flameshot.org> |
| Repository | <https://github.com/flameshot-org/flameshot> |
| Host | github.com |
| Languages | C++ |
| GUI framework | Qt 6 |
| Build system | CMake |
| Capture backend | XDG Screenshot portal first; direct X11 as option and fallback |
| Multimedia framework | None (stills only) |
| Image formats | PNG verified; other formats not verified |
| Video formats | None |
| Audio | None |
| Hardware acceleration | Not applicable |
| X11 | Yes |
| Wayland | Yes, portal; README labels GNOME and Plasma Wayland support experimental |
| Desktop integration | Tray icon, D-Bus interface, .desktop launcher |
| Configuration | GUI plus INI file and `flameshot config` |
| CLI | Yes |
| Plugins | None found |
| Maintenance | Active |
| Archived | No |
| Latest release | v15.0.0 (release, 2026-12-16) |
| Last commit | 2026-12-19 |
| Default branch | master |
| Open issues | 776 (issues and pull requests) |
| License | GPL-3.0 |
| Strengths | Mature annotation workflow; portal-first capture with explicit failure states |
| Limitations | Screenshots only; shortcut setup is manual on several desktops |

### KDE Spectacle

Sources: [30][11][31][32][33][34][35] and repository metadata [27].

| Attribute | Value |
| --- | --- |
| Official site | <https://invent.kde.org/plasma/spectacle> |
| Repository | <https://invent.kde.org/plasma/spectacle> |
| Host | invent.kde.org |
| Languages | C++ |
| GUI framework | Qt 6, QML, KDE Frameworks 6 |
| Build system | CMake (C++23) |
| Capture backend | KWin ScreenShot3 D-Bus API; XCB on X11; KWin screencast protocol for video |
| Multimedia framework | KPipeWire recording |
| Image formats | Configurable format and quality |
| Video formats | WebM (VP9), MP4 (H.264), animated WebP, GIF |
| Audio | System audio and microphone |
| Hardware acceleration | Encoder chosen by KPipeWire; hardware H.264 described as common |
| X11 | Screenshots only |
| Wayland | Yes, on KWin only |
| Desktop integration | Global shortcuts, notifications, D-Bus |
| Configuration | KConfig XT settings dialog |
| CLI | Yes |
| Plugins | None found |
| Maintenance | Active |
| Archived | Not reported by the API |
| Latest release | v6.8.4 (tag, 2026-12-01) |
| Last commit | 2026-12-22 |
| Default branch | master |
| Open issues | Unknown |
| License | Several SPDX licenses (GPL and LGPL variants) |
| Strengths | Separate image and video platform interfaces with null fallbacks; OCR and annotation |
| Limitations | Needs KWin authorization; recording is unavailable on X11 |

### gnome-screenshot

Sources: [36][37][38][39][3] and repository metadata [27].

| Attribute | Value |
| --- | --- |
| Official site | <https://gitlab.gnome.org/Archive/gnome-screenshot> |
| Repository | <https://gitlab.gnome.org/Archive/gnome-screenshot> |
| Host | gitlab.gnome.org |
| Languages | C |
| GUI framework | GTK 3, libhandy |
| Build system | Meson |
| Capture backend | GNOME Shell and X11 backends |
| Multimedia framework | None (stills only) |
| Image formats | Not verified |
| Video formats | None |
| Audio | None |
| Hardware acceleration | Not applicable |
| X11 | Yes (optional build feature) |
| Wayland | Only through the GNOME Shell backend; today's Shell restricts callers |
| Desktop integration | GNOME (legacy) |
| Configuration | Not verified |
| CLI | Yes |
| Plugins | None found |
| Maintenance | Unmaintained (README) |
| Archived | Not reported by the API |
| Latest release | 41.0 (tag, 2021-11-14) |
| Last commit | 2025-12-24 |
| Default branch | master |
| Open issues | Unknown |
| License | GNU General Public License v2.0 or later |
| Strengths | Small, readable backend split |
| Limitations | Unmaintained by its own README; standard GNOME sessions no longer use it |

### GNOME Shell

Sources: [3][25][1] and repository metadata [27].

| Attribute | Value |
| --- | --- |
| Official site | <https://gitlab.gnome.org/GNOME/gnome-shell> |
| Repository | <https://gitlab.gnome.org/GNOME/gnome-shell> |
| Host | gitlab.gnome.org |
| Languages | JavaScript, C |
| GUI framework | Shell toolkit (St, Clutter) |
| Build system | Meson |
| Capture backend | Compositor-internal; private D-Bus services |
| Multimedia framework | GStreamer |
| Image formats | PNG |
| Video formats | MP4 (H.264), WebM |
| Audio | Microphone; system audio not found in the inspected code |
| Hardware acceleration | VA-API H.264 pipelines with software fallback |
| X11 | No (Mutter dropped its X11 backend in 50) |
| Wayland | Yes, GNOME only |
| Desktop integration | Built into the desktop |
| Configuration | Minimal by design |
| CLI | No standalone CLI found |
| Plugins | Not applicable |
| Maintenance | Active |
| Archived | Not reported by the API |
| Latest release | 50.7 (tag, 2026-12-04); newest stable tag 51.2 (2026-11-27) |
| Last commit | 2026-12-21 |
| Default branch | main |
| Open issues | Unknown |
| License | GNU General Public License v2.0 or later |
| Strengths | Ordered pipeline list with a crash blocklist; fragmented MP4 |
| Limitations | Screenshot D-Bus API restricted to two allowed senders |

### ScreenGrab

Sources: [40][41][7] and repository metadata [27].

| Attribute | Value |
| --- | --- |
| Official site | <https://github.com/lxqt/screengrab> |
| Repository | <https://github.com/lxqt/screengrab> |
| Host | github.com |
| Languages | C++ |
| GUI framework | Qt 6 |
| Build system | CMake |
| Capture backend | X11; wlr-screencopy on Wayland |
| Multimedia framework | None (stills only) |
| Image formats | PNG, JPEG |
| Video formats | None |
| Audio | None |
| Hardware acceleration | Not applicable |
| X11 | Yes |
| Wayland | Compositors with wlr-screencopy only |
| Desktop integration | LXQt project; D-Bus notifications optional |
| Configuration | GUI and INI file |
| CLI | Yes |
| Plugins | Modules directory; stable plugin API not verified |
| Maintenance | Active |
| Archived | No |
| Latest release | 3.3.0 (release, 2026-11-04) |
| Last commit | 2026-12-22 |
| Default branch | master |
| Open issues | 16 (issues and pull requests) |
| License | GPL-2.0 |
| Strengths | Light, desktop-independent |
| Limitations | Window capture on X11 only; relies on a deprecated Wayland protocol |

### xfce4-screenshooter

Sources: [42][43][44][45][46][47][48] and repository metadata [27].

| Attribute | Value |
| --- | --- |
| Official site | <https://docs.xfce.org/apps/xfce4-screenshooter/start> |
| Repository | <https://gitlab.xfce.org/apps/xfce4-screenshooter> |
| Host | gitlab.xfce.org |
| Languages | C |
| GUI framework | GTK 3 |
| Build system | Meson |
| Capture backend | X11; ext-image-copy-capture and wlr-screencopy on Wayland |
| Multimedia framework | None (stills only) |
| Image formats | PNG, JPEG, BMP; WebP, JPEG XL, AVIF listed as optional |
| Video formats | None |
| Audio | None |
| Hardware acceleration | Not applicable |
| X11 | Yes |
| Wayland | Yes on compositors with those protocols; no active window |
| Desktop integration | Xfce panel plugin |
| Configuration | GUI plus custom actions |
| CLI | Yes |
| Plugins | Custom actions (scripts) |
| Maintenance | Active |
| Archived | Not reported by the API |
| Latest release | xfce4-screenshooter-1.11.4 (tag, 2026-12-03) |
| Last commit | 2026-12-22 |
| Default branch | master |
| Open issues | Unknown |
| License | GNU General Public License v2.0 or later |
| Strengths | Parallel X11/Wayland modules behind one capture API |
| Limitations | Active window missing on Wayland |

### Shutter

Sources: [49][50][51][52] and repository metadata [27].

| Attribute | Value |
| --- | --- |
| Official site | <https://shutter-project.org/> |
| Repository | <https://github.com/shutter-project/shutter> |
| Host | github.com |
| Languages | Perl |
| GUI framework | GTK 3 |
| Build system | Not verified |
| Capture backend | X11; XDG Screenshot portal on Wayland |
| Multimedia framework | None (stills only) |
| Image formats | Not verified |
| Video formats | None |
| Audio | None |
| Hardware acceleration | Not applicable |
| X11 | Yes |
| Wayland | Limited, stated by the application itself |
| Desktop integration | Not verified |
| Configuration | Not verified |
| CLI | Not verified |
| Plugins | Image effect plugins |
| Maintenance | Maintenance mode (FAQ) |
| Archived | No |
| Latest release | v0.99.7 (release, 2026-05-11) |
| Last commit | 2026-08-25 |
| Default branch | master |
| Open issues | 318 (issues and pull requests) |
| License | GPL-3.0 |
| Strengths | Rich editor: censoring, numbering, effects |
| Limitations | Mostly in maintenance mode according to its FAQ |

### Ksnip

Sources: [53][54][17] and repository metadata [27].

| Attribute | Value |
| --- | --- |
| Official site | <https://github.com/ksnip/ksnip> |
| Repository | <https://github.com/ksnip/ksnip> |
| Host | github.com |
| Languages | C++ |
| GUI framework | Qt |
| Build system | CMake (C++17) |
| Capture backend | X11, KDE, GNOME and portal image grabbers chosen by a factory |
| Multimedia framework | None (stills only) |
| Image formats | Configurable; full list not verified |
| Video formats | None |
| Audio | None |
| Hardware acceleration | Not applicable |
| X11 | Yes |
| Wayland | Yes; feature set differs by compositor |
| Desktop integration | Linux, Windows, macOS |
| Configuration | Extensive GUI |
| CLI | Yes |
| Plugins | OCR plugin |
| Maintenance | Active commits; seeking co-maintainers |
| Archived | No |
| Latest release | v1.10.1 (release, 2023-03-15) |
| Last commit | 2026-12-22 |
| Default branch | master |
| Open issues | 345 (issues and pull requests) |
| License | GPL-3.0 |
| Strengths | Published support matrix per platform; grabber factory |
| Limitations | Maintainer is looking for co-maintainers; last stable release in 2023 |

### HotShots

Sources: [55][56] and repository metadata [27].

| Attribute | Value |
| --- | --- |
| Official site | <https://github.com/obiwankennedy/HotShots> |
| Repository | <https://github.com/obiwankennedy/HotShots> |
| Host | github.com |
| Languages | C++ |
| GUI framework | Qt 5 |
| Build system | qmake |
| Capture backend | Not verified |
| Multimedia framework | None (stills only) |
| Image formats | "A variety of image formats"; list not verified |
| Video formats | None |
| Audio | None |
| Hardware acceleration | Not applicable |
| X11 | Yes (Qt X11 Extras) |
| Wayland | Unknown |
| Desktop integration | Linux, Windows |
| Configuration | Not verified |
| CLI | Not verified |
| Plugins | Not verified |
| Maintenance | Dormant since 2021 |
| Archived | No |
| Latest release | None published on the host |
| Last commit | 2021-03-11 |
| Default branch | master |
| Open issues | 10 (issues and pull requests) |
| License | GPL-2.0 |
| Strengths | Annotation and upload in one tool |
| Limitations | No commit since 2021-03-11; no published release on GitHub |

### gscreenshot

Sources: [18][57] and repository metadata [27].

| Attribute | Value |
| --- | --- |
| Official site | <https://github.com/thenaterhood/gscreenshot> |
| Repository | <https://github.com/thenaterhood/gscreenshot> |
| Host | github.com |
| Languages | Python |
| GUI framework | GTK (PyGObject) |
| Build system | setuptools |
| Capture backend | Delegates to scrot, ImageMagick, grim, portal, PIL, imlib2 |
| Multimedia framework | None (stills only) |
| Image formats | BMP, EPS, GIF, JPEG, PCX, PDF, PPM, TIFF, PNG, WebP |
| Video formats | None |
| Audio | None |
| Hardware acceleration | Not applicable |
| X11 | Yes |
| Wayland | Yes, through helper tools or portal |
| Desktop integration | Notifications through notify-send |
| Configuration | Not verified |
| CLI | Yes |
| Plugins | Backend modules |
| Maintenance | Active |
| Archived | No |
| Latest release | v3.11.1 (release, 2026-04-21) |
| Last commit | 2026-12-17 |
| Default branch | dev |
| Open issues | 3 (issues and pull requests) |
| License | GPL-2.0 |
| Strengths | Capability detection with graceful degradation |
| Limitations | Behavior depends on installed external tools |

### scrot

Sources: [58][59] and repository metadata [27].

| Attribute | Value |
| --- | --- |
| Official site | <https://github.com/resurrecting-open-source-projects/scrot> |
| Repository | <https://github.com/resurrecting-open-source-projects/scrot> |
| Host | github.com |
| Languages | C |
| GUI framework | None (CLI) |
| Build system | Autotools |
| Capture backend | X11 through Imlib2, XComposite, XFixes, XRandR |
| Multimedia framework | None (stills only) |
| Image formats | PNG, JPEG, GIF and other Imlib2 formats |
| Video formats | None |
| Audio | None |
| Hardware acceleration | Not applicable |
| X11 | Yes |
| Wayland | No |
| Desktop integration | None |
| Configuration | Command line |
| CLI | Yes |
| Plugins | None |
| Maintenance | Active |
| Archived | No |
| Latest release | 2.0.0 (release, 2026-03-17) |
| Last commit | 2026-10-16 |
| Default branch | master |
| Open issues | 17 (issues and pull requests) |
| License | MIT-feh (README) |
| Strengths | Scriptable; countdown, monitor and stack capture |
| Limitations | X11 only |

### maim

Sources: [16][60] and repository metadata [27].

| Attribute | Value |
| --- | --- |
| Official site | <https://github.com/naelstrof/maim> |
| Repository | <https://github.com/naelstrof/maim> |
| Host | github.com |
| Languages | C++ |
| GUI framework | None (CLI) |
| Build system | CMake (C++17) |
| Capture backend | X11: XComposite, XFixes, XRandR, XRender |
| Multimedia framework | None (stills only) |
| Image formats | PNG, JPEG, BMP documented; libwebp is a build dependency |
| Video formats | None |
| Audio | None |
| Hardware acceleration | Not applicable |
| X11 | Yes |
| Wayland | No |
| Desktop integration | None |
| Configuration | Command line |
| CLI | Yes |
| Plugins | slop shaders |
| Maintenance | Active |
| Archived | No |
| Latest release | v5.8.2 (release, 2026-06-19) |
| Last commit | 2026-05-28 |
| Default branch | master |
| Open issues | 57 (issues and pull requests) |
| License | Not classified by the API |
| Strengths | Cursor blending; masks off-screen pixels; pipes to stdout |
| Limitations | X11 only |

### xwd

Sources: [61] and repository metadata [27].

| Attribute | Value |
| --- | --- |
| Official site | <https://gitlab.freedesktop.org/xorg/app/xwd> |
| Repository | <https://gitlab.freedesktop.org/xorg/app/xwd> |
| Host | gitlab.freedesktop.org |
| Languages | C |
| GUI framework | None (CLI) |
| Build system | Meson and Autotools |
| Capture backend | X11 window dump |
| Multimedia framework | None (stills only) |
| Image formats | XWD dump format |
| Video formats | None |
| Audio | None |
| Hardware acceleration | Not applicable |
| X11 | Yes |
| Wayland | No |
| Desktop integration | None |
| Configuration | Command line |
| CLI | Yes |
| Plugins | None |
| Maintenance | Active |
| Archived | Not reported by the API |
| Latest release | xwd-1.0.10 (tag, 2026-07-11) |
| Last commit | 2026-07-11 |
| Default branch | master |
| Open issues | Unknown |
| License | MIT Open Group variant |
| Strengths | Reference X.Org client |
| Limitations | Special dump format needs conversion |

### Satty

Sources: [62][63] and repository metadata [27].

| Attribute | Value |
| --- | --- |
| Official site | <https://github.com/Satty-org/Satty> |
| Repository | <https://github.com/Satty-org/Satty> |
| Host | github.com |
| Languages | Rust |
| GUI framework | GTK 4, libadwaita (Relm4) |
| Build system | Cargo |
| Capture backend | None: annotates an image made by another tool |
| Multimedia framework | None (stills only) |
| Image formats | Not verified |
| Video formats | None |
| Audio | None |
| Hardware acceleration | OpenGL canvas |
| X11 | Unknown |
| Wayland | Yes |
| Desktop integration | Pairs with grim on wlroots compositors |
| Configuration | TOML file and CLI |
| CLI | Yes |
| Plugins | None found |
| Maintenance | Active |
| Archived | No |
| Latest release | v0.23.1 (release, 2026-12-21) |
| Last commit | 2026-12-21 |
| Default branch | main |
| Open issues | 80 (issues and pull requests) |
| License | MPL-2.0 |
| Strengths | Focused annotation step after capture |
| Limitations | Not a capture tool |


## 8. Recorder profiles

### OBS Studio

Sources: [64][65][66][67][68][69][70][71][72][21][12][73][74][75] and repository metadata [27].

| Attribute | Value |
| --- | --- |
| Official site | <https://obsproject.com> |
| Repository | <https://github.com/obsproject/obs-studio> |
| Host | github.com |
| Languages | C, C++ |
| GUI framework | Qt 6 |
| Build system | CMake |
| Capture backend | XSHM and XComposite on X11; ScreenCast portal with PipeWire on Wayland |
| Multimedia framework | libobs, FFmpeg, x264, vendor encoders |
| Image formats | Not verified |
| Video formats | Many through FFmpeg; full list not verified |
| Audio | PulseAudio, ALSA, JACK plugins; multi-source mixer |
| Hardware acceleration | VA-API, NVENC, QSV plugins |
| X11 | Yes |
| Wayland | Yes, portal |
| Desktop integration | Tray option; cross-platform |
| Configuration | Profiles and scene collections |
| CLI | Yes (start options) |
| Plugins | Yes: sources, outputs, encoders, services |
| Maintenance | Active |
| Archived | No |
| Latest release | 33.0.3 (release, 2026-11-22) |
| Last commit | 2026-12-18 |
| Default branch | master |
| Open issues | 1224 (issues and pull requests) |
| License | GPL-2.0 |
| Strengths | Cleanest separation of capture, encoding and output |
| Limitations | Large scope; heavier than a capture utility |

### Kooha

Sources: [76][13][26][77] and repository metadata [27].

| Attribute | Value |
| --- | --- |
| Official site | <https://github.com/SeaDve/Kooha> |
| Repository | <https://github.com/SeaDve/Kooha> |
| Host | github.com |
| Languages | Rust |
| GUI framework | GTK 4, libadwaita |
| Build system | Meson with Cargo |
| Capture backend | ScreenCast portal with PipeWire |
| Multimedia framework | GStreamer |
| Image formats | None |
| Video formats | WebM, MP4, GIF, Matroska |
| Audio | Microphone, desktop audio, or both |
| Hardware acceleration | Experimental VA H.264 profile |
| X11 | Portal-dependent; not verified |
| Wayland | Yes, portal |
| Desktop integration | GNOME-style |
| Configuration | Small GUI; YAML profiles |
| CLI | No documented recording CLI |
| Plugins | None |
| Maintenance | Active |
| Archived | No |
| Latest release | v2.3.2 (release, 2026-06-05) |
| Last commit | 2026-12-17 |
| Default branch | main |
| Open issues | 100 (issues and pull requests) |
| License | GPL-3.0 |
| Strengths | Compact portal, PipeWire and GStreamer example |
| Limitations | Window recording and hardware encoding are flagged experimental |

### vokoscreenNG

Sources: [78][79][80][81] and repository metadata [27].

| Attribute | Value |
| --- | --- |
| Official site | <https://github.com/vkohaupt/vokoscreenNG> |
| Repository | <https://github.com/vkohaupt/vokoscreenNG> |
| Host | github.com |
| Languages | C++ |
| GUI framework | Qt 6 (6.9 or later) |
| Build system | qmake (C++17) |
| Capture backend | GStreamer ximagesrc on X11; portal with PipeWire on Wayland |
| Multimedia framework | GStreamer |
| Image formats | Not verified |
| Video formats | MKV, MP4, GIF; WebM not verified |
| Audio | Multiple sources through PulseAudio |
| Hardware acceleration | Not verified |
| X11 | Yes |
| Wayland | Yes, separate Wayland main window |
| Desktop integration | Tray; Linux and Windows |
| Configuration | Detailed GUI |
| CLI | Not verified |
| Plugins | None found |
| Maintenance | Active |
| Archived | No |
| Latest release | 4.11.0 (release, 2026-10-02) |
| Last commit | 2026-12-21 |
| Default branch | 3.0 |
| Open issues | 171 (issues and pull requests) |
| License | GPL-2.0 |
| Strengths | Teaching tools: click display, halo, magnifier, countdown, camera |
| Limitations | No install target; X11 and Wayland user interfaces are duplicated |

### vokoscreen

Sources: [82] and repository metadata [27].

| Attribute | Value |
| --- | --- |
| Official site | <https://github.com/vkohaupt/vokoscreen> |
| Repository | <https://github.com/vkohaupt/vokoscreen> |
| Host | github.com |
| Languages | Not reported by the API |
| GUI framework | Not verified |
| Build system | Not verified |
| Capture backend | Not verified |
| Multimedia framework | Not verified |
| Image formats | Not verified |
| Video formats | Not verified |
| Audio | Not verified |
| Hardware acceleration | Not verified |
| X11 | Not verified |
| Wayland | Not verified |
| Desktop integration | Not verified |
| Configuration | Not verified |
| CLI | Not verified |
| Plugins | Not verified |
| Maintenance | Superseded by vokoscreenNG |
| Archived | No |
| Latest release | None published on the host |
| Last commit | 2021-01-17 |
| Default branch | main |
| Open issues | 0 (issues and pull requests) |
| License | Not reported by the API |
| Strengths | Historical predecessor of vokoscreenNG |
| Limitations | Repository now only points to vokoscreenNG |

### SimpleScreenRecorder

Sources: [83][84][85][86][87][88][89][90] and repository metadata [27].

| Attribute | Value |
| --- | --- |
| Official site | <https://www.maartenbaert.be/simplescreenrecorder/> |
| Repository | <https://github.com/MaartenBaert/ssr> |
| Host | github.com |
| Languages | C++ |
| GUI framework | Qt 4, 5 or 6 |
| Build system | CMake (C++11) |
| Capture backend | X11 with MIT-SHM; OpenGL injection; V4L2; PipeWire in the development branch |
| Multimedia framework | FFmpeg |
| Image formats | None |
| Video formats | MKV, MP4, WebM, OGG and other FFmpeg muxers |
| Audio | ALSA, PulseAudio, JACK |
| Hardware acceleration | Not verified |
| X11 | Yes |
| Wayland | Development branch only; user must type the PipeWire source |
| Desktop integration | Tray, hotkeys |
| Configuration | Detailed GUI and settings files |
| CLI | Yes (start options) |
| Plugins | None |
| Maintenance | Active commits; no tag since 2021 |
| Archived | No |
| Latest release | 0.4.4 (tag, 2021-05-24) |
| Last commit | 2026-08-14 |
| Default branch | master |
| Open issues | 531 (issues and pull requests) |
| License | GPL-3.0 |
| Strengths | Best documented A/V drift correction found in this study |
| Limitations | Last tag is 0.4.4 (2021), which has no PipeWire code |

### wf-recorder

Sources: [15][91][22][92][7] and repository metadata [27].

| Attribute | Value |
| --- | --- |
| Official site | <https://github.com/ammen99/wf-recorder> |
| Repository | <https://github.com/ammen99/wf-recorder> |
| Host | github.com |
| Languages | C++ |
| GUI framework | None (CLI) |
| Build system | Meson (C++17) |
| Capture backend | wlr-screencopy, shared memory or DMA-BUF |
| Multimedia framework | FFmpeg |
| Image formats | None |
| Video formats | Any FFmpeg muxer |
| Audio | PulseAudio or PipeWire backend |
| Hardware acceleration | VA-API |
| X11 | No |
| Wayland | Compositors with wlr-screencopy |
| Desktop integration | None |
| Configuration | Command line |
| CLI | Yes |
| Plugins | FFmpeg filters |
| Maintenance | Active |
| Archived | No |
| Latest release | v0.6.0 (release, 2025-10-17) |
| Last commit | 2026-12-19 |
| Default branch | master |
| Open issues | 60 (issues and pull requests) |
| License | MIT |
| Strengths | Small, MIT-licensed FFmpeg pipeline |
| Limitations | Bound to a deprecated protocol in the inspected source |

### wl-screenrec

Sources: [23][93] and repository metadata [27].

| Attribute | Value |
| --- | --- |
| Official site | <https://github.com/rosalyntg/wl-screenrec> |
| Repository | <https://github.com/rosalyntg/wl-screenrec> |
| Host | github.com |
| Languages | Rust |
| GUI framework | None (CLI) |
| Build system | Cargo |
| Capture backend | ext-image-copy-capture or wlr-screencopy with DMA-BUF |
| Multimedia framework | FFmpeg |
| Image formats | None |
| Video formats | FFmpeg muxers |
| Audio | FFmpeg capture devices |
| Hardware acceleration | VA-API; Vulkan is experimental |
| X11 | No |
| Wayland | Compositors with those protocols |
| Desktop integration | None |
| Configuration | Command line |
| CLI | Yes |
| Plugins | None |
| Maintenance | Active |
| Archived | No |
| Latest release | v0.3.3 (release, 2026-12-12) |
| Last commit | 2026-12-12 |
| Default branch | main |
| Open issues | 29 (issues and pull requests) |
| License | Apache-2.0 |
| Strengths | Frames stay on the GPU; history buffer |
| Limitations | A region cannot span displays |

### GPU Screen Recorder

Sources: [94][95] and repository metadata [27].

| Attribute | Value |
| --- | --- |
| Official site | <https://git.dec05eba.com/gpu-screen-recorder/about/> |
| Repository | <https://git.dec05eba.com/gpu-screen-recorder/> |
| Host | git.dec05eba.com |
| Languages | C |
| GUI framework | None (CLI); separate GTK and overlay front ends |
| Build system | Meson |
| Capture backend | KMS helper, ScreenCast portal, X11 window capture, NvFBC |
| Multimedia framework | FFmpeg |
| Image formats | JPEG, PNG |
| Video formats | H.264, HEVC, AV1, VP8, VP9 |
| Audio | Device and per-application audio; Opus, AAC, MP3 |
| Hardware acceleration | VA-API, NVENC; Vulkan video is experimental |
| X11 | Yes |
| Wayland | Yes |
| Desktop integration | systemd user service; separate UI |
| Configuration | Command line, environment file |
| CLI | Yes, plus IPC socket |
| Plugins | Yes: rendering plugins |
| Maintenance | Active according to its README content; dates not verified |
| Archived | Not verified |
| Latest release | 6.2.4 in meson.build; date not verified |
| Last commit | Not verified (page behind an anti-bot challenge) |
| Default branch | master |
| Open issues | Not verified |
| License | GPL-3.0-only (README) |
| Strengths | GPU-only path, replay buffer, IPC control |
| Limitations | Monitor capture needs a root-capable KMS helper on AMD, Intel and Wayland |

### Wayfarer

Sources: [96][97] and repository metadata [27].

| Attribute | Value |
| --- | --- |
| Official site | <https://codeberg.org/stronnag/wayfarer> |
| Repository | <https://codeberg.org/stronnag/wayfarer> |
| Host | codeberg.org |
| Languages | Vala |
| GUI framework | GTK 4 |
| Build system | Meson |
| Capture backend | ScreenCast portal with PipeWire; X11 deprecated |
| Multimedia framework | GStreamer |
| Image formats | None |
| Video formats | MKV, MP4, WebM |
| Audio | Opus or MP3 through PulseAudio API |
| Hardware acceleration | VA-API encoders when GStreamer reports them |
| X11 | Deprecated |
| Wayland | Yes, portal; wlroots desktops "may work" |
| Desktop integration | GNOME focus |
| Configuration | GSettings |
| CLI | Not verified |
| Plugins | None |
| Maintenance | Low activity in 2026, on Codeberg |
| Archived | No on Codeberg; the GitHub copy is archived |
| Latest release | 1.4.0 (tag, 2025-10-09) |
| Last commit | 2026-03-01 |
| Default branch | master |
| Open issues | 1 |
| License | GPL-3.0-or-later (README) |
| Strengths | Clear portal token management |
| Limitations | Window selection not supported |

### Green Recorder

Sources: [98] and repository metadata [27].

| Attribute | Value |
| --- | --- |
| Official site | <https://github.com/mhsabbagh/green-recorder> |
| Repository | <https://github.com/mhsabbagh/green-recorder> |
| Host | github.com |
| Languages | Python 2 |
| GUI framework | GTK 3 |
| Build system | setuptools |
| Capture backend | GNOME Shell D-Bus screencast on Wayland; FFmpeg on X11 |
| Multimedia framework | FFmpeg |
| Image formats | None |
| Video formats | MKV, AVI, MP4, WMV, GIF, NUT; WebM on GNOME Wayland |
| Audio | Selectable input |
| Hardware acceleration | Not verified |
| X11 | Yes |
| Wayland | GNOME only (historical) |
| Desktop integration | Tray icon |
| Configuration | GUI |
| CLI | Not verified |
| Plugins | None |
| Maintenance | Archived |
| Archived | Yes |
| Latest release | 3.2.2 (release, 2019-03-17) |
| Last commit | 2019-08-03 |
| Default branch | master |
| Open issues | 24 (issues and pull requests) |
| License | GPL-3.0 |
| Strengths | Early Wayland recorder on GNOME |
| Limitations | Archived; needs Python 2; merges audio and video after recording |

### Peek

Sources: [99][100] and repository metadata [27].

| Attribute | Value |
| --- | --- |
| Official site | <https://github.com/phw/peek> |
| Repository | <https://github.com/phw/peek> |
| Host | github.com |
| Languages | Vala |
| GUI framework | GTK 3 |
| Build system | Meson |
| Capture backend | X11; GNOME Shell recorder under XWayland |
| Multimedia framework | FFmpeg, GStreamer, gifski |
| Image formats | None |
| Video formats | GIF, APNG, WebM |
| Audio | None (silent by design) |
| Hardware acceleration | Not verified |
| X11 | Yes |
| Wayland | GNOME through XWayland only |
| Desktop integration | GTK desktops |
| Configuration | GUI |
| CLI | Not verified |
| Plugins | None |
| Maintenance | Deprecated and archived |
| Archived | Yes |
| Latest release | 1.5.1 (release, 2020-02-19) |
| Last commit | 2025-09-24 |
| Default branch | main |
| Open issues | 5 (issues and pull requests) |
| License | GPL-3.0 |
| Strengths | Excellent single-purpose user experience |
| Limitations | Declared deprecated; repository archived |

### recordMyDesktop

Sources: [101][102] and repository metadata [27].

| Attribute | Value |
| --- | --- |
| Official site | <https://enselic.github.io/recordmydesktop/> |
| Repository | <https://github.com/Enselic/recordmydesktop> |
| Host | github.com |
| Languages | C |
| GUI framework | CLI; GTK and Qt front ends partly ported |
| Build system | Autotools |
| Capture backend | X11 with shared memory and XDamage |
| Multimedia framework | libogg, libvorbis, libtheora |
| Image formats | None |
| Video formats | OGV (Theora) |
| Audio | ALSA, JACK |
| Hardware acceleration | Not verified |
| X11 | Yes |
| Wayland | No |
| Desktop integration | None |
| Configuration | Command line |
| CLI | Yes |
| Plugins | None |
| Maintenance | Dormant since 2023 |
| Archived | No |
| Latest release | v0.4.0 (release, 2021-04-05) |
| Last commit | 2023-05-09 |
| Default branch | main |
| Open issues | 16 (issues and pull requests) |
| License | Not verified |
| Strengths | Damage-driven X11 capture; crash rescue option |
| Limitations | Last commit 2023-05-09; one format |

### Kazam

Sources: [103][104] and repository metadata [27].

| Attribute | Value |
| --- | --- |
| Official site | <https://launchpad.net/kazam> |
| Repository | <https://github.com/niknah/kazam> |
| Host | github.com |
| Languages | Python |
| GUI framework | GTK 3 |
| Build system | setuptools |
| Capture backend | GStreamer ximagesrc |
| Multimedia framework | GStreamer |
| Image formats | Not verified |
| Video formats | WebM, MP4, AVI |
| Audio | PulseAudio inputs and monitors |
| Hardware acceleration | Not verified |
| X11 | Yes |
| Wayland | Not verified |
| Desktop integration | Global shortcuts |
| Configuration | GUI |
| CLI | Not verified |
| Plugins | None |
| Maintenance | Fork examined; last commit 2025-01-02 |
| Archived | No |
| Latest release | v1.4.4 (tag, 2021-03-19) |
| Last commit | 2025-01-02 |
| Default branch | master |
| Open issues | 0 (issues and pull requests) |
| License | GPL-3.0 |
| Strengths | Simple combined tool: screenshots and screencasts |
| Limitations | Upstream lives on Launchpad and was not examined; data below is for a GitHub fork |


## 9. Related documents

- [Competitive analysis](COMPETITIVE_ANALYSIS.md)
- [Application comparison](APPLICATION_COMPARISON.md)
- [Architecture comparison](ARCHITECTURE_COMPARISON.md)
- [Wayland ecosystem](WAYLAND_ECOSYSTEM_ANALYSIS.md) and [X11 ecosystem](X11_ECOSYSTEM_ANALYSIS.md)
- [Recommended technology stack](RECOMMENDED_TECHNOLOGY_STACK.md)

## References

- [1] Mutter NEWS (X11 backend disabled in 49, dropped in 50.alpha). <https://gitlab.gnome.org/GNOME/mutter/-/blob/main/NEWS>
- [2] KDE blog: Going all-in on a Wayland future. <https://blogs.kde.org/2025/11/26/going-all-in-on-a-wayland-future/>
- [3] GNOME Shell, js/ui/screenshot.js. <https://gitlab.gnome.org/GNOME/gnome-shell/-/blob/main/js/ui/screenshot.js>
- [4] zkde_screencast_unstable_v1 protocol. <https://invent.kde.org/libraries/plasma-wayland-protocols/-/blob/master/src/protocols/zkde-screencast-unstable-v1.xml>
- [5] xdg-desktop-portal-xapp, xapp.portal. <https://github.com/linuxmint/xdg-desktop-portal-xapp/blob/HEAD/data/xapp.portal>
- [6] xdg-desktop-portal-lxqt, lxqt.portal. <https://github.com/lxqt/xdg-desktop-portal-lxqt/blob/HEAD/data/lxqt.portal>
- [7] wlr-screencopy-unstable-v1 protocol (deprecated). <https://gitlab.freedesktop.org/wlroots/wlr-protocols/-/blob/master/unstable/wlr-screencopy-unstable-v1.xml>
- [8] wlroots 0.19.0 release notes. <https://gitlab.freedesktop.org/wlroots/wlroots/-/releases/0.19.0>
- [9] xdg-desktop-portal 1.22.0, Screenshot.xml (version 3). <https://github.com/flatpak/xdg-desktop-portal/blob/1.22.0/data/org.freedesktop.portal.Screenshot.xml>
- [10] xdg-desktop-portal 1.18.4, Screenshot.xml (version 2). <https://github.com/flatpak/xdg-desktop-portal/blob/1.18.4/data/org.freedesktop.portal.Screenshot.xml>
- [11] KDE Spectacle, PlatformLoader.cpp. <https://invent.kde.org/plasma/spectacle/-/blob/master/src/Platforms/PlatformLoader.cpp>
- [12] OBS Studio, linux-pipewire/screencast-portal.c. <https://github.com/obsproject/obs-studio/blob/HEAD/plugins/linux-pipewire/screencast-portal.c>
- [13] Kooha, src/pipeline.rs. <https://github.com/SeaDve/Kooha/blob/HEAD/src/pipeline.rs>
- [14] grim, main.c. <https://gitlab.freedesktop.org/emersion/grim/-/blob/master/main.c>
- [15] wf-recorder README. <https://github.com/ammen99/wf-recorder/blob/HEAD/README.md>
- [16] maim README. <https://github.com/naelstrof/maim/blob/HEAD/README.md>
- [17] Ksnip, ImageGrabberFactory.cpp. <https://github.com/ksnip/ksnip/blob/HEAD/src/backend/imageGrabber/ImageGrabberFactory.cpp>
- [18] gscreenshot README. <https://github.com/thenaterhood/gscreenshot/blob/HEAD/README.md>
- [19] Flameshot, src/utils/screengrabber.cpp. <https://github.com/flameshot-org/flameshot/blob/HEAD/src/utils/screengrabber.cpp>
- [20] Flameshot v15.0.0 release notes. <https://github.com/flameshot-org/flameshot/releases/tag/v15.0.0>
- [21] OBS Studio, linux-pipewire/pipewire.c. <https://github.com/obsproject/obs-studio/blob/HEAD/plugins/linux-pipewire/pipewire.c>
- [22] wf-recorder, src/main.cpp. <https://github.com/ammen99/wf-recorder/blob/HEAD/src/main.cpp>
- [23] wl-screenrec README. <https://github.com/rosalyntg/wl-screenrec/blob/HEAD/README.md>
- [24] KDE Plasma 6.8 announcement. <https://kde.org/announcements/plasma/6/6.8.0/>
- [25] GNOME Shell, screencastService.js. <https://gitlab.gnome.org/GNOME/gnome-shell/-/blob/main/js/dbusServices/screencast/screencastService.js>
- [26] Kooha, profiles.yml. <https://github.com/SeaDve/Kooha/blob/HEAD/data/resources/profiles.yml>
- [27] Repository metadata snapshot, collected 2026-12-22 (see REPOSITORIES.md for the endpoints). <https://docs.github.com/en/rest/repos/repos>
- [28] Flameshot README. <https://github.com/flameshot-org/flameshot/blob/HEAD/README.md>
- [29] Flameshot, CMakeLists.txt. <https://github.com/flameshot-org/flameshot/blob/HEAD/CMakeLists.txt>
- [30] KDE Spectacle README. <https://invent.kde.org/plasma/spectacle/-/blob/master/README.md>
- [31] KDE Spectacle, ImagePlatformKWin.cpp. <https://invent.kde.org/plasma/spectacle/-/blob/master/src/Platforms/ImagePlatformKWin.cpp>
- [32] KDE Spectacle, VideoPlatformWayland.cpp. <https://invent.kde.org/plasma/spectacle/-/blob/master/src/Platforms/VideoPlatformWayland.cpp>
- [33] KDE Spectacle, VideoPlatform.h (formats). <https://invent.kde.org/plasma/spectacle/-/blob/master/src/Platforms/VideoPlatform.h>
- [34] KDE Spectacle, spectacle.kcfg (settings). <https://invent.kde.org/plasma/spectacle/-/blob/master/src/Gui/SettingsDialog/spectacle.kcfg>
- [35] KDE Spectacle, CommandLineOptions.h. <https://invent.kde.org/plasma/spectacle/-/blob/master/src/CommandLineOptions.h>
- [36] gnome-screenshot README (archived). <https://gitlab.gnome.org/Archive/gnome-screenshot/-/blob/master/README.md>
- [37] gnome-screenshot, meson.build. <https://gitlab.gnome.org/Archive/gnome-screenshot/-/blob/master/meson.build>
- [38] gnome-screenshot, screenshot-application.c. <https://gitlab.gnome.org/Archive/gnome-screenshot/-/blob/master/src/screenshot-application.c>
- [39] gnome-screenshot, src directory (shell and X11 backends). <https://gitlab.gnome.org/Archive/gnome-screenshot/-/tree/master/src>
- [40] ScreenGrab README. <https://github.com/lxqt/screengrab/blob/HEAD/README.md>
- [41] ScreenGrab, src/core/config.cpp. <https://github.com/lxqt/screengrab/blob/HEAD/src/core/config.cpp>
- [42] xfce4-screenshooter README. <https://gitlab.xfce.org/apps/xfce4-screenshooter/-/blob/master/README.md>
- [43] xfce4-screenshooter, meson.build. <https://gitlab.xfce.org/apps/xfce4-screenshooter/-/blob/master/meson.build>
- [44] xfce4-screenshooter NEWS. <https://gitlab.xfce.org/apps/xfce4-screenshooter/-/blob/master/NEWS>
- [45] xfce4-screenshooter, screenshooter-format.c. <https://gitlab.xfce.org/apps/xfce4-screenshooter/-/blob/master/lib/screenshooter-format.c>
- [46] xfce4-screenshooter, src/main.c. <https://gitlab.xfce.org/apps/xfce4-screenshooter/-/blob/master/src/main.c>
- [47] xfce4-screenshooter, lib directory. <https://gitlab.xfce.org/apps/xfce4-screenshooter/-/tree/master/lib>
- [48] Xfce Wayland development roadmap. <https://wiki.xfce.org/releng/wayland_roadmap>
- [49] Shutter project site. <https://shutter-project.org/>
- [50] Shutter FAQ. <https://shutter-project.org/faq-help/>
- [51] Shutter, bin/shutter. <https://github.com/shutter-project/shutter/blob/HEAD/bin/shutter>
- [52] Shutter README. <https://github.com/shutter-project/shutter/blob/HEAD/README>
- [53] Ksnip README. <https://github.com/ksnip/ksnip/blob/HEAD/README.md>
- [54] Ksnip, CMakeLists.txt. <https://github.com/ksnip/ksnip/blob/HEAD/CMakeLists.txt>
- [55] HotShots repository. <https://github.com/obiwankennedy/HotShots>
- [56] HotShots, HotShots.pro. <https://github.com/obiwankennedy/HotShots/blob/HEAD/HotShots.pro>
- [57] gscreenshot, pyproject.toml. <https://github.com/thenaterhood/gscreenshot/blob/HEAD/pyproject.toml>
- [58] scrot README. <https://github.com/resurrecting-open-source-projects/scrot/blob/HEAD/README.md>
- [59] scrot manual page. <https://github.com/resurrecting-open-source-projects/scrot/blob/HEAD/man/scrot.txt>
- [60] maim, CMakeLists.txt. <https://github.com/naelstrof/maim/blob/HEAD/CMakeLists.txt>
- [61] xwd manual page source. <https://gitlab.freedesktop.org/xorg/app/xwd/-/blob/master/man/xwd.man>
- [62] Satty README. <https://github.com/Satty-org/Satty/blob/HEAD/README.md>
- [63] Satty, Cargo.toml. <https://github.com/Satty-org/Satty/blob/HEAD/Cargo.toml>
- [64] OBS Studio README. <https://github.com/obsproject/obs-studio/blob/HEAD/README.rst>
- [65] OBS Studio, OBSBasicSettings.cpp. <https://github.com/obsproject/obs-studio/blob/HEAD/frontend/settings/OBSBasicSettings.cpp>
- [66] OBS Studio, obs-x264.c. <https://github.com/obsproject/obs-studio/blob/HEAD/plugins/obs-x264/obs-x264.c>
- [67] OBS Studio, xcomposite-input.c. <https://github.com/obsproject/obs-studio/blob/HEAD/plugins/linux-capture/xcomposite-input.c>
- [68] OBS Studio, libobs/obs-hotkey.c. <https://github.com/obsproject/obs-studio/blob/HEAD/libobs/obs-hotkey.c>
- [69] OBS Studio, frontend/cmake/ui-qt.cmake. <https://github.com/obsproject/obs-studio/blob/HEAD/frontend/cmake/ui-qt.cmake>
- [70] OBS Studio backend design. <https://docs.obsproject.com/backend-design>
- [71] OBS Studio, plugins/CMakeLists.txt. <https://github.com/obsproject/obs-studio/blob/HEAD/plugins/CMakeLists.txt>
- [72] OBS Studio, plugins/linux-capture. <https://github.com/obsproject/obs-studio/tree/HEAD/plugins/linux-capture>
- [73] OBS Studio, libobs/obs-output.c. <https://github.com/obsproject/obs-studio/blob/HEAD/libobs/obs-output.c>
- [74] OBS Studio, plugins/obs-ffmpeg/CMakeLists.txt. <https://github.com/obsproject/obs-studio/blob/HEAD/plugins/obs-ffmpeg/CMakeLists.txt>
- [75] OBS Studio, frontend/obs-main.cpp (CLI options). <https://github.com/obsproject/obs-studio/blob/HEAD/frontend/obs-main.cpp>
- [76] Kooha README. <https://github.com/SeaDve/Kooha/blob/HEAD/README.md>
- [77] Kooha, Cargo.toml. <https://github.com/SeaDve/Kooha/blob/HEAD/Cargo.toml>
- [78] vokoscreenNG README. <https://github.com/vkohaupt/vokoscreenNG#readme>
- [79] vokoscreenNG, src/vokoscreenNG.pro. <https://github.com/vkohaupt/vokoscreenNG/blob/3.0/src/vokoscreenNG.pro>
- [80] vokoscreenNG, src/mainwindow.cpp. <https://github.com/vkohaupt/vokoscreenNG/blob/3.0/src/mainwindow.cpp>
- [81] vokoscreenNG, src/wayland directory. <https://github.com/vkohaupt/vokoscreenNG/tree/3.0/src/wayland>
- [82] vokoscreen (original) README. <https://github.com/vkohaupt/vokoscreen/blob/HEAD/README.md>
- [83] SimpleScreenRecorder README. <https://github.com/MaartenBaert/ssr/blob/HEAD/README.md>
- [84] SimpleScreenRecorder, CMakeLists.txt. <https://github.com/MaartenBaert/ssr/blob/HEAD/CMakeLists.txt>
- [85] SimpleScreenRecorder, Synchronizer.cpp. <https://github.com/MaartenBaert/ssr/blob/HEAD/src/AV/Output/Synchronizer.cpp>
- [86] SimpleScreenRecorder, X11Input.cpp. <https://github.com/MaartenBaert/ssr/blob/HEAD/src/AV/Input/X11Input.cpp>
- [87] SimpleScreenRecorder, PipeWireInput.h. <https://github.com/MaartenBaert/ssr/blob/HEAD/src/AV/Input/PipeWireInput.h>
- [88] SimpleScreenRecorder, PageInput.cpp. <https://github.com/MaartenBaert/ssr/blob/HEAD/src/GUI/PageInput.cpp>
- [89] SimpleScreenRecorder, PageOutput.cpp. <https://github.com/MaartenBaert/ssr/blob/HEAD/src/GUI/PageOutput.cpp>
- [90] SimpleScreenRecorder 0.4.4, src/CMakeLists.txt. <https://github.com/MaartenBaert/ssr/blob/0.4.4/src/CMakeLists.txt>
- [91] wf-recorder, meson.build. <https://github.com/ammen99/wf-recorder/blob/HEAD/meson.build>
- [92] wf-recorder manual page. <https://github.com/ammen99/wf-recorder/blob/HEAD/manpage/wf-recorder.1>
- [93] wl-screenrec, Cargo.toml. <https://github.com/rosalyntg/wl-screenrec/blob/HEAD/Cargo.toml>
- [94] GPU Screen Recorder README. <https://git.dec05eba.com/gpu-screen-recorder/about/>
- [95] GPU Screen Recorder, meson.build. <https://git.dec05eba.com/gpu-screen-recorder/tree/meson.build>
- [96] Wayfarer, active Codeberg repository. <https://codeberg.org/stronnag/wayfarer>
- [97] Wayfarer, archived GitHub repository. <https://github.com/stronnag/wayfarer>
- [98] Green Recorder README (archived). <https://github.com/mhsabbagh/green-recorder/blob/HEAD/README.md>
- [99] Peek README (archived). <https://github.com/phw/peek/blob/HEAD/README.md>
- [100] Peek, src/defaults.vala. <https://github.com/phw/peek/blob/HEAD/src/defaults.vala>
- [101] recordMyDesktop README. <https://github.com/Enselic/recordmydesktop/blob/HEAD/README.md>
- [102] recordMyDesktop, rmd_parseargs.c. <https://github.com/Enselic/recordmydesktop/blob/HEAD/recordmydesktop/src/rmd_parseargs.c>
- [103] Kazam README (fork). <https://github.com/niknah/kazam/blob/HEAD/README.md>
- [104] Kazam, backend/gstreamer.py. <https://github.com/niknah/kazam/blob/HEAD/kazam/backend/gstreamer.py>
