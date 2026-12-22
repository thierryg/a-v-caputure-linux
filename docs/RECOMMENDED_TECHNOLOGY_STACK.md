# Recommended Technology Stack

Research date: 2026-12-22. This document turns the research into recommendations. The binding decision belongs in [ADR-0001](adr/ADR-0001-capture-backend-architecture.md).

## 1. Summary

| Area | Recommendation | Main alternative |
| --- | --- | --- |
| Language | C++20 | Rust |
| GUI, D-Bus, translations | Qt 6 | GTK 4 |
| X11 capture | XCB with MIT-SHM, XComposite, XFixes, RandR | Xlib |
| Wayland screenshots | XDG Screenshot portal | `ext-image-copy-capture-v1` |
| Wayland video | XDG ScreenCast portal with PipeWire | `ext-image-copy-capture-v1` |
| Audio | libpulse | libpipewire |
| Encoding and muxing | FFmpeg libraries | GStreamer |
| Tests | GoogleTest | Qt Test |
| Build | CMake | Meson |

## 2. Language: C++20

The capture and media libraries have C interfaces, and Qt has a C++ interface. C++20 reaches both without a binding layer. The compilers listed for Qt 6 on Linux start at GCC 10 [1]. The full reasoning, including the case for Rust, is in the [language comparison](PROGRAMMING_LANGUAGE_COMPARISON.md).

## 3. GUI: Qt 6

**For:**

- One toolkit covers widgets, D-Bus, settings, and translations. Portals are D-Bus interfaces, so Qt D-Bus is directly useful [2].
- Flameshot, Spectacle, ScreenGrab, vokoscreenNG, and OBS Studio use Qt 6 [3][4][5][6][7].
- LGPL 3 fits an MIT project when Qt is linked dynamically [8].

**Against:** the dependency is large, and some modules are GPL only [8].

**GTK 4** would integrate better with GNOME. It is a C library and would need a C++ binding.

## 4. X11 capture: XCB

XCB offers latency hiding, direct protocol access, and better threading support than Xlib [9]. MIT-SHM keeps image data out of the socket [10]. XComposite gives access to window storage [11], and XFixes delivers the cursor [12].

GNOME and Plasma are leaving X11 sessions [13][14]. Keep this backend complete but small.

## 5. Wayland capture: portal and PipeWire

- GNOME, KDE, wlroots compositors, Hyprland, and COSMIC provide both capture interfaces through their backends [15][16][17][18][19].
- GNOME Shell and KWin reserve their private interfaces [20][21].
- The desktop asks the user for permission, so no elevated rights are needed.

**Limits to design for:**

1. No region source: crop in the application [22].
2. No system audio in the ScreenCast interface [22].
3. The xapp backend for Cinnamon, MATE, and Xfce has no ScreenCast [23].
4. Interface versions differ: read `version` and `AvailableTargets` at run time [24][25].

**Why not the compositor protocol first?** `ext-image-copy-capture-v1` is still in the testing phase [26]. It is a good later addition for wlroots desktops, because it avoids the dialog. `wlr-screencopy` is deprecated [27] and should not be added.

## 6. Audio: libpulse

PipeWire supports PulseAudio clients [28], so one API works with both servers. The library needs single-threaded access to each context [29], which fits a dedicated audio thread.

A native PipeWire audio client would remove one dependency. wf-recorder supports both and selects one at build time or by option [30]. Add it only if a concrete need appears.

## 7. Encoding: FFmpeg or GStreamer

| Criterion | FFmpeg libraries | GStreamer |
| --- | --- | --- |
| Model | Library calls: send frame, receive packet [31] | Graph of plugin elements [32] |
| Control of queues and timestamps | In the application | In the framework, with a shared clock [33] |
| Portal and PipeWire input | Own PipeWire client needed | Ready-made element, used by Kooha [34] |
| A/V synchronization | Own code needed | Built in |
| Encoder options | Direct access to codec options | Through element properties |
| Runtime availability | Depends on the FFmpeg build | Depends on installed plugins |
| Users in this study | OBS Studio, SimpleScreenRecorder, wf-recorder, wl-screenrec, GPU Screen Recorder | GNOME Shell, Kooha, vokoscreenNG, Wayfarer |
| License | LGPL, or GPL with some options [35] | LGPL core, plugins vary [32] |

**Recommendation: FFmpeg.** The application needs detailed codec settings and its own test sources, and all detailed recorders in this study except vokoscreenNG use it.

**The honest cost:** the project must write the PipeWire client, the synchronization, and the clock handling. GStreamer would provide them. If synchronization problems stay open after the first milestone, reconsider GStreamer behind the same encoder interface.

```mermaid
flowchart LR
    B[Capture backend interface] --> E[Encoder interface]
    E --> F[FFmpeg implementation]
    E -.-> G[Possible GStreamer implementation]
    F --> O[Output file]
```

## 8. Hardware encoding

Make a list of candidates, open each encoder with the real settings, and fall back to software. GNOME Shell uses this idea with pipelines [36]. Start with VA-API and NVENC through FFmpeg. Vulkan video is marked experimental in both projects that offer it [37][38].

## 9. Image formats

| Format | Library |
| --- | --- |
| PNG, JPEG, BMP | Qt image plugins |
| TIFF, WebP | Qt plugins or the libraries directly |
| AVIF | libavif |

Check the installed plugins at run time. Do not offer a format that cannot be written.

## 10. Rules that follow from the research

1. Capture never calls the encoder directly. A bounded queue sits between them.
2. All timestamps use one monotonic clock.
3. Every backend reports its capabilities.
4. A null or synthetic backend exists for tests.
5. Portal failures are normal states with clear messages.
6. No code is copied from GPL projects.

## 11. Risks

| Risk | Likelihood | Response |
| --- | --- | --- |
| Portal backend is missing or limited | High on small desktops | Diagnostics and documentation |
| A/V drift in long recordings | Medium | Drift measurement and a 30-minute test |
| DMA-BUF negotiation fails on a driver | Medium | Shared memory fallback, as PipeWire recommends [39] |
| Encoder missing in the distribution build | Medium | Run-time query and alternatives |
| X11 use declines | High | Keep the backend isolated |

Likelihood values are **analysis**.

## 12. Related documents

- [Architecture](ARCHITECTURE.md) and [Capture backends](CAPTURE_BACKENDS.md)
- [Competitive analysis](COMPETITIVE_ANALYSIS.md)
- [License analysis](OPEN_SOURCE_LICENSE_ANALYSIS.md)

## References

- [1] Qt for Linux: supported platforms. <https://doc.qt.io/qt-6/linux.html>
- [2] Qt D-Bus. <https://doc.qt.io/qt-6/qtdbus-index.html>
- [3] Flameshot, CMakeLists.txt. <https://github.com/flameshot-org/flameshot/blob/HEAD/CMakeLists.txt>
- [4] KDE Spectacle, CMakeLists.txt. <https://invent.kde.org/plasma/spectacle/-/blob/master/CMakeLists.txt>
- [5] ScreenGrab README. <https://github.com/lxqt/screengrab/blob/HEAD/README.md>
- [6] vokoscreenNG README. <https://github.com/vkohaupt/vokoscreenNG#readme>
- [7] OBS Studio, frontend/cmake/ui-qt.cmake. <https://github.com/obsproject/obs-studio/blob/HEAD/frontend/cmake/ui-qt.cmake>
- [8] Qt licensing. <https://doc.qt.io/qt-6/licensing.html>
- [9] XCB project site. <https://xcb.freedesktop.org/>
- [10] MIT-SHM: The MIT Shared Memory Extension. <https://www.x.org/releases/current/doc/xextproto/shm.html>
- [11] X Composite extension protocol. <https://gitlab.freedesktop.org/xorg/proto/xorgproto/-/blob/master/compositeproto.txt>
- [12] X Fixes extension protocol. <https://gitlab.freedesktop.org/xorg/proto/xorgproto/-/blob/master/fixesproto.txt>
- [13] Mutter NEWS (X11 backend disabled in 49, dropped in 50.alpha). <https://gitlab.gnome.org/GNOME/mutter/-/blob/main/NEWS>
- [14] KDE blog: Going all-in on a Wayland future. <https://blogs.kde.org/2025/11/26/going-all-in-on-a-wayland-future/>
- [15] xdg-desktop-portal-gnome, src/meson.build (interfaces). <https://gitlab.gnome.org/GNOME/xdg-desktop-portal-gnome/-/blob/main/src/meson.build>
- [16] xdg-desktop-portal-kde, kde.portal. <https://invent.kde.org/plasma/xdg-desktop-portal-kde/-/blob/master/data/kde.portal>
- [17] xdg-desktop-portal-wlr, wlr.portal. <https://github.com/emersion/xdg-desktop-portal-wlr/blob/HEAD/wlr.portal>
- [18] xdg-desktop-portal-hyprland, hyprland.portal. <https://github.com/hyprwm/xdg-desktop-portal-hyprland/blob/HEAD/hyprland.portal>
- [19] xdg-desktop-portal-cosmic, cosmic.portal. <https://github.com/pop-os/xdg-desktop-portal-cosmic/blob/HEAD/data/cosmic.portal>
- [20] GNOME Shell, js/ui/screenshot.js. <https://gitlab.gnome.org/GNOME/gnome-shell/-/blob/main/js/ui/screenshot.js>
- [21] zkde_screencast_unstable_v1 protocol. <https://invent.kde.org/libraries/plasma-wayland-protocols/-/blob/master/src/protocols/zkde-screencast-unstable-v1.xml>
- [22] XDG Desktop Portal: ScreenCast. <https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.ScreenCast.html>
- [23] xdg-desktop-portal-xapp, xapp.portal. <https://github.com/linuxmint/xdg-desktop-portal-xapp/blob/HEAD/data/xapp.portal>
- [24] xdg-desktop-portal 1.18.4, Screenshot.xml (version 2). <https://github.com/flatpak/xdg-desktop-portal/blob/1.18.4/data/org.freedesktop.portal.Screenshot.xml>
- [25] xdg-desktop-portal 1.22.0, Screenshot.xml (version 3). <https://github.com/flatpak/xdg-desktop-portal/blob/1.22.0/data/org.freedesktop.portal.Screenshot.xml>
- [26] ext-image-copy-capture-v1 protocol. <https://gitlab.freedesktop.org/wayland/wayland-protocols/-/blob/main/staging/ext-image-copy-capture/ext-image-copy-capture-v1.xml>
- [27] wlr-screencopy-unstable-v1 protocol (deprecated). <https://gitlab.freedesktop.org/wlroots/wlr-protocols/-/blob/master/unstable/wlr-screencopy-unstable-v1.xml>
- [28] PipeWire README. <https://gitlab.freedesktop.org/pipewire/pipewire/-/blob/master/README.md>
- [29] PulseAudio client API overview. <https://www.freedesktop.org/software/pulseaudio/doxygen/index.html>
- [30] wf-recorder, meson.build. <https://github.com/ammen99/wf-recorder/blob/HEAD/meson.build>
- [31] FFmpeg send/receive encoding API. <https://ffmpeg.org/doxygen/trunk/group__lavc__encdec.html>
- [32] GStreamer licensing advisory. <https://gstreamer.freedesktop.org/documentation/frequently-asked-questions/licensing.html>
- [33] GStreamer clocks and synchronization. <https://gstreamer.freedesktop.org/documentation/application-development/advanced/clocks.html>
- [34] Kooha, src/pipeline.rs. <https://github.com/SeaDve/Kooha/blob/HEAD/src/pipeline.rs>
- [35] FFmpeg LICENSE.md. <https://github.com/FFmpeg/FFmpeg/blob/HEAD/LICENSE.md>
- [36] GNOME Shell, screencastService.js. <https://gitlab.gnome.org/GNOME/gnome-shell/-/blob/main/js/dbusServices/screencast/screencastService.js>
- [37] GPU Screen Recorder README. <https://git.dec05eba.com/gpu-screen-recorder/about/>
- [38] wl-screenrec, Cargo.toml. <https://github.com/rosalyntg/wl-screenrec/blob/HEAD/Cargo.toml>
- [39] PipeWire: DMA-BUF Sharing (documentation source). <https://gitlab.freedesktop.org/pipewire/pipewire/-/blob/master/doc/dox/internals/dma-buf.dox>
