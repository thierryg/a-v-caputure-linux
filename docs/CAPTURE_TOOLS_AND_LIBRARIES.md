# Capture Tools and Libraries

Research date: 2026-12-22. This document covers the low-level parts of the ecosystem. Versions come from the metadata snapshot [1].

## 1. Separate the layers first

| Question | Layer | Wrong assumption |
| --- | --- | --- |
| How do clients talk to the display server? | Display protocol | "Wayland captures the screen" |
| How are pixels copied? | Capture API | "XCB is a capture API": it is a client library |
| Who grants permission? | Integration framework | "The portal records video": it only sets up the session |
| How do frames travel? | Media transport | "PipeWire encodes video" |
| Who compresses? | Encoding library | "FFmpeg can capture any Wayland desktop" |

## 2. X11 components

| Component | Latest tag in the snapshot | Last commit | Role |
| --- | --- | --- | --- |
| libX11 | 1.8.14 (2026-10-16) | 2026-11-19 | Xlib client library |
| libxcb | 1.17.0 (2024-04-15) | 2026-11-11 | XCB client library |
| libXext | 1.3.7 (2026-01-25) | 2026-11-26 | Contains the XShm client API |
| libXcomposite | 0.4.7 (2026-01-25) | 2026-11-23 | Off-screen window storage |
| libXdamage | 1.1.7 (2026-01-25) | 2026-11-23 | Change reports |
| libXfixes | 6.0.2 (2025-09-01) | 2026-11-23 | Cursor image and regions |

The [X11 analysis](X11_ECOSYSTEM_ANALYSIS.md) explains the mechanisms.

## 3. Wayland capture components

### 3.1 wlroots

wlroots is a library for building compositors, not an application library [2]. The latest tag in the snapshot is 0.20.3 (2026-12-15). Version 0.19.0 introduced `ext-image-capture-source-v1` and `ext-image-copy-capture-v1` [3].

### 3.2 wlr-screencopy versus ext-image-copy-capture

`wlr-screencopy-unstable-v1` carries a deprecation note and names its replacement [4]. The replacement splits the work into two protocols: one creates a source from an output or a toplevel [5], and the other copies that source into client buffers [6].

### 3.3 grim and slurp

- **grim** writes images of outputs or regions, and of toplevels with `-T` [7]. The inspected code supports both capture protocols [8]. Latest tag: 1.5.0 (2025-07-06).
- **slurp** lets the user select a region and prints it [9]. It captures nothing. Latest release: 1.5.0 (2023-12-14).

Two portal backends run these tools for screenshots [10][11].

## 4. PipeWire

PipeWire is a server and an API for multimedia pipelines. Processes exchange content by passing file descriptors [12]. Latest tag: 1.6.12 (2026-11-26).

What a consumer must handle:

1. Format negotiation through parameter events [13].
2. Buffers: dequeue, use, then queue again. A buffer stays valid until the remove event [13].
3. DMA-BUF negotiation with modifiers, plus a second format entry for the shared memory fallback [14].

```mermaid
sequenceDiagram
    participant C as Consumer
    participant P as PipeWire
    participant S as Compositor stream
    C->>P: Connect with DMA-BUF and memory formats
    P->>S: Negotiate a format
    P-->>C: param_changed
    C->>P: Buffer parameters
    loop Each frame
        P-->>C: process event
        C->>P: Dequeue buffer
        C->>P: Queue buffer
    end
```

## 5. xdg-desktop-portal

| Component | Latest release or tag | Capture interfaces |
| --- | --- | --- |
| xdg-desktop-portal (front end) | 1.22.2 (2026-12-16) | Defines them [15][16] |
| gnome backend | 51.0 (2026-09-13) | Screenshot, ScreenCast [17] |
| kde backend | 6.8.4 (2026-12-01) | Screenshot, ScreenCast [18] |
| wlr backend | 0.9.0 (2026-11-12) | Screenshot, ScreenCast [19] |
| hyprland backend | 1.5.0 (2026-10-28) | Screenshot, ScreenCast [20] |
| xapp backend | master.mint27 (2026-12-14) | Screenshot only [21] |
| gtk backend | 1.15.3 (2025-03-21) | None [22] |
| lxqt backend | 1.5.0 (2026-11-04) | None [23] |

## 6. Audio

The PulseAudio client library offers a simple synchronous API and an asynchronous one with a threaded main loop. It is not thread-safe by itself: one context must be used from one thread at a time [24]. PipeWire supports PulseAudio applications [12], so one client API covers both servers.

System audio comes from a monitor source. The wl-screenrec manual shows the pattern: record the `.monitor` device of an output [25].

## 7. Encoding and muxing

### 7.1 FFmpeg

- The encoding API separates input from output: `avcodec_send_frame` and `avcodec_receive_packet` [26].
- The caller must drain the encoder at the end by sending a null frame [26]. Without this step, the last frames are lost.
- The project page lists 9.1 (2026-11-20) as the newest stable release, and it still updates the 7.1 and 8.x branches [27].

### 7.2 GStreamer

GStreamer is a plugin-based framework under the LGPL [28]. Pipelines share a clock, and elements timestamp buffers against it [29]. Latest tag in the snapshot: 1.28.10 (2026-12-10).

### 7.3 Image codecs

| Library | Format | License note |
| --- | --- | --- |
| libpng | PNG | [30] |
| libjpeg-turbo | JPEG | [31] |
| libtiff | TIFF | [32] |
| libwebp | WebP | [33] |
| libavif | AVIF | [34] |

## 8. Selection guide

| Need | Choose | Avoid |
| --- | --- | --- |
| Screenshot on any Wayland desktop | Screenshot portal | Private desktop APIs |
| Video on any Wayland desktop | ScreenCast portal and PipeWire | `wlr-screencopy` |
| Screenshot or video on X11 | XCB with MIT-SHM | GetImage for video |
| One window on X11 | XComposite | Cropping the root window |
| Audio on PulseAudio and PipeWire | libpulse | Two separate audio backends at the start |
| Encoding | FFmpeg libraries | Running the `ffmpeg` program for core functions |

The last column is **analysis** for this project, not a general judgment.

## References

- [1] Repository metadata snapshot, collected 2026-12-22 (see REPOSITORIES.md for the endpoints). <https://docs.github.com/en/rest/repos/repos>
- [2] wlroots README. <https://gitlab.freedesktop.org/wlroots/wlroots/-/blob/master/README.md>
- [3] wlroots 0.19.0 release notes. <https://gitlab.freedesktop.org/wlroots/wlroots/-/releases/0.19.0>
- [4] wlr-screencopy-unstable-v1 protocol (deprecated). <https://gitlab.freedesktop.org/wlroots/wlr-protocols/-/blob/master/unstable/wlr-screencopy-unstable-v1.xml>
- [5] ext-image-capture-source-v1 protocol. <https://gitlab.freedesktop.org/wayland/wayland-protocols/-/blob/main/staging/ext-image-capture-source/ext-image-capture-source-v1.xml>
- [6] ext-image-copy-capture-v1 protocol. <https://gitlab.freedesktop.org/wayland/wayland-protocols/-/blob/main/staging/ext-image-copy-capture/ext-image-copy-capture-v1.xml>
- [7] grim README. <https://gitlab.freedesktop.org/emersion/grim/-/blob/master/README.md>
- [8] grim, main.c. <https://gitlab.freedesktop.org/emersion/grim/-/blob/master/main.c>
- [9] slurp README. <https://github.com/emersion/slurp/blob/HEAD/README.md>
- [10] xdg-desktop-portal-wlr, screenshot.c. <https://github.com/emersion/xdg-desktop-portal-wlr/blob/HEAD/src/screenshot/screenshot.c>
- [11] xdg-desktop-portal-hyprland, Screenshot.cpp. <https://github.com/hyprwm/xdg-desktop-portal-hyprland/blob/HEAD/src/portals/Screenshot.cpp>
- [12] PipeWire README. <https://gitlab.freedesktop.org/pipewire/pipewire/-/blob/master/README.md>
- [13] PipeWire: Streams. <https://docs.pipewire.org/page_streams.html>
- [14] PipeWire: DMA-BUF Sharing (documentation source). <https://gitlab.freedesktop.org/pipewire/pipewire/-/blob/master/doc/dox/internals/dma-buf.dox>
- [15] XDG Desktop Portal: ScreenCast. <https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.ScreenCast.html>
- [16] XDG Desktop Portal: Screenshot. <https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.Screenshot.html>
- [17] xdg-desktop-portal-gnome, src/meson.build (interfaces). <https://gitlab.gnome.org/GNOME/xdg-desktop-portal-gnome/-/blob/main/src/meson.build>
- [18] xdg-desktop-portal-kde, kde.portal. <https://invent.kde.org/plasma/xdg-desktop-portal-kde/-/blob/master/data/kde.portal>
- [19] xdg-desktop-portal-wlr, wlr.portal. <https://github.com/emersion/xdg-desktop-portal-wlr/blob/HEAD/wlr.portal>
- [20] xdg-desktop-portal-hyprland, hyprland.portal. <https://github.com/hyprwm/xdg-desktop-portal-hyprland/blob/HEAD/hyprland.portal>
- [21] xdg-desktop-portal-xapp, xapp.portal. <https://github.com/linuxmint/xdg-desktop-portal-xapp/blob/HEAD/data/xapp.portal>
- [22] xdg-desktop-portal-gtk, gtk.portal.in. <https://github.com/flatpak/xdg-desktop-portal-gtk/blob/HEAD/data/gtk.portal.in>
- [23] xdg-desktop-portal-lxqt, lxqt.portal. <https://github.com/lxqt/xdg-desktop-portal-lxqt/blob/HEAD/data/lxqt.portal>
- [24] PulseAudio client API overview. <https://www.freedesktop.org/software/pulseaudio/doxygen/index.html>
- [25] wl-screenrec README. <https://github.com/rosalyntg/wl-screenrec/blob/HEAD/README.md>
- [26] FFmpeg send/receive encoding API. <https://ffmpeg.org/doxygen/trunk/group__lavc__encdec.html>
- [27] FFmpeg download page (stable releases). <https://ffmpeg.org/download.html>
- [28] GStreamer licensing advisory. <https://gstreamer.freedesktop.org/documentation/frequently-asked-questions/licensing.html>
- [29] GStreamer clocks and synchronization. <https://gstreamer.freedesktop.org/documentation/application-development/advanced/clocks.html>
- [30] libpng LICENSE. <https://github.com/pnggroup/libpng/blob/libpng16/LICENSE>
- [31] libjpeg-turbo LICENSE.md. <https://github.com/libjpeg-turbo/libjpeg-turbo/blob/HEAD/LICENSE.md>
- [32] libtiff LICENSE.md. <https://gitlab.com/libtiff/libtiff/-/blob/master/LICENSE.md>
- [33] libwebp COPYING. <https://github.com/webmproject/libwebp/blob/HEAD/COPYING>
- [34] libavif LICENSE. <https://github.com/AOMediaCodec/libavif/blob/HEAD/LICENSE>
