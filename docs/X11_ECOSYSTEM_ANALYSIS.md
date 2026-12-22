# X11 Ecosystem Analysis

Research date: 2026-12-22. Performance statements are theoretical; see the [performance comparison](PERFORMANCE_COMPARISON.md).

## 1. Position of X11 in 2026

- Mutter dropped its X11 backend in 50.alpha [1].
- KDE announced a Wayland-exclusive Plasma 6.8 and support for the older X11 session into early 2027 [2]. The same text points to long-term distributions that keep an X11 session until 2032.
- Xfce keeps its X11 window manager and builds a separate Wayland compositor [3].

**Analysis:** X11 capture still has users on long-term distributions and on lightweight desktops. It should be a complete backend, but new design work should favor Wayland.

**Xwayland is not a substitute.** An X11 capture client under Xwayland does not see native Wayland windows. Spectacle avoids its XCB platform when `XDG_SESSION_TYPE` is `wayland` [4].

## 2. Client libraries

| Library | Description | Consequence |
| --- | --- | --- |
| Xlib | Original C client library | Global error handler model; `Not verified` in this study |
| XCB | Replacement with a small footprint, latency hiding, direct protocol access, and better threading support [5] | Requests return cookies; replies and errors are explicit |

OBS Studio links XCB with its XFixes, RandR, SHM, Xinerama, and Composite modules for X11 capture [6]. Spectacle uses XCB with XFixes, Image, Cursor, and RandR modules [7].

## 3. Capture mechanisms

### 3.1 Core GetImage

The server copies pixels into a reply that travels through the X connection. Every implementation supports it. SimpleScreenRecorder uses `XGetImage` when shared memory is not available [8].

### 3.2 MIT-SHM

The image data lives in a shared memory segment, so it does not pass through the interprocess channel. The specification mentions real gains for large images [9]. Limits:

- The extension is optional, and the client must query it [9].
- It relies on shared memory on the same machine [9]. A remote display needs the GetImage fallback.

### 3.3 XComposite

A redirected window is rendered to off-screen storage, and `NameWindowPixmap` gives access to it [10]. This allows the capture of a window that other windows cover. A new pixmap is created each time the window is mapped or resized [10], so the client must request it again.

### 3.4 XDamage

The extension reports changed areas. It delivers no pixels. Rectangles can cover more than the real change [11]. It is useful to skip unchanged frames: `ximagesrc` uses it when available [12].

### 3.5 XFixes

`GetCursorImage` returns the cursor image as 32-bit ARGB with its position and hot spot [13]. Screen content copied from the root window normally lacks the hardware cursor, so the client must blend it. SimpleScreenRecorder does this [8].

### 3.6 RandR

RandR describes monitors. OBS Studio uses it to select one screen [14], and scrot uses it for its monitor option [15].

## 4. Combining the extensions

```mermaid
flowchart TB
    S[Start] --> K{Target}
    K -->|Screen or region| R[Root window with RandR geometry]
    K -->|Window| W[XComposite pixmap]
    R --> M{MIT-SHM available?}
    W --> M
    M -->|Yes| H[SHM GetImage]
    M -->|No| G[Core GetImage]
    H --> C[Blend the XFixes cursor]
    G --> C
    C --> O[Frame]
```

## 5. Comparison

| Mechanism | Complexity | Relative cost | Strength | Weakness |
| --- | --- | --- | --- | --- |
| GetImage | Low | High: copy through the socket | Always works | Unsuitable for large video |
| MIT-SHM | Medium | Medium: server copy into shared memory | Good for video | Local only; still a CPU copy |
| XComposite | Medium | Adds redirection cost | Covered windows | Pixmap changes on resize |
| XDamage | Medium | Lowers average cost | Skips idle frames | Reports can be too broad |
| XFixes cursor | Low | Low | Exact cursor | Blending is the client's job |

The complexity and cost columns are **analysis**, not measurements.

## 6. Tools and what they show

| Tool | Mechanisms | Lesson | Source |
| --- | --- | --- | --- |
| scrot | Imlib2, XComposite, XFixes, XRandR | Simple command-line contract | [16] |
| maim | XComposite, XFixes, XRandR, XRender | Masks pixels that lie off-screen | [17] |
| xwd | Window dump | Reference client; special format | [18] |
| xfce4-screenshooter | X11 module next to a Wayland module | Same public API for both | [19] |
| SimpleScreenRecorder | SHM, XFixes, multi-threaded output | Fallbacks and synchronization | [8][20] |
| OBS Studio | XCB SHM, XComposite | Platform check at module load | [6] |
| FFmpeg x11grab | libxcb | Quick prototype; region and cursor options | [21] |

FFmpeg also documents `kmsgrab`, which reads the scanout buffer. It needs DRM master or `CAP_SYS_ADMIN` [21], so it is not suitable for a desktop application without a privileged helper.

## 7. Security

X11 has no consent step in the mechanisms above: a client that can connect can read the root window. **Analysis:** the application should show clearly when a recording is active, because the desktop does not do it on X11.

## 8. Recommendations

1. Use XCB, not Xlib, for the capture backend.
2. Use MIT-SHM first and GetImage as fallback, with the choice visible in the log.
3. Use XComposite for windows, and name the pixmap again after a resize.
4. Blend the cursor from XFixes. Cache it by its serial number.
5. Treat XDamage as an optimization to add after measurements.
6. Refuse the X11 backend in a Wayland session, unless the user forces it for tests.

See the [Wayland analysis](WAYLAND_ECOSYSTEM_ANALYSIS.md) and [Capture backends](CAPTURE_BACKENDS.md).

## References

- [1] Mutter NEWS (X11 backend disabled in 49, dropped in 50.alpha). <https://gitlab.gnome.org/GNOME/mutter/-/blob/main/NEWS>
- [2] KDE blog: Going all-in on a Wayland future. <https://blogs.kde.org/2025/11/26/going-all-in-on-a-wayland-future/>
- [3] Xfce Wayland development roadmap. <https://wiki.xfce.org/releng/wayland_roadmap>
- [4] KDE Spectacle, PlatformLoader.cpp. <https://invent.kde.org/plasma/spectacle/-/blob/master/src/Platforms/PlatformLoader.cpp>
- [5] XCB project site. <https://xcb.freedesktop.org/>
- [6] OBS Studio, plugins/linux-capture. <https://github.com/obsproject/obs-studio/tree/HEAD/plugins/linux-capture>
- [7] KDE Spectacle, CMakeLists.txt. <https://invent.kde.org/plasma/spectacle/-/blob/master/CMakeLists.txt>
- [8] SimpleScreenRecorder, X11Input.cpp. <https://github.com/MaartenBaert/ssr/blob/HEAD/src/AV/Input/X11Input.cpp>
- [9] MIT-SHM: The MIT Shared Memory Extension. <https://www.x.org/releases/current/doc/xextproto/shm.html>
- [10] X Composite extension protocol. <https://gitlab.freedesktop.org/xorg/proto/xorgproto/-/blob/master/compositeproto.txt>
- [11] X Damage extension protocol. <https://gitlab.freedesktop.org/xorg/proto/xorgproto/-/blob/master/damageproto.txt>
- [12] GStreamer ximagesrc. <https://gstreamer.freedesktop.org/documentation/ximagesrc/index.html>
- [13] X Fixes extension protocol. <https://gitlab.freedesktop.org/xorg/proto/xorgproto/-/blob/master/fixesproto.txt>
- [14] OBS Studio, xshm-input.c. <https://github.com/obsproject/obs-studio/blob/HEAD/plugins/linux-capture/xshm-input.c>
- [15] scrot manual page. <https://github.com/resurrecting-open-source-projects/scrot/blob/HEAD/man/scrot.txt>
- [16] scrot README. <https://github.com/resurrecting-open-source-projects/scrot/blob/HEAD/README.md>
- [17] maim README. <https://github.com/naelstrof/maim/blob/HEAD/README.md>
- [18] xwd manual page source. <https://gitlab.freedesktop.org/xorg/app/xwd/-/blob/master/man/xwd.man>
- [19] xfce4-screenshooter, lib directory. <https://gitlab.xfce.org/apps/xfce4-screenshooter/-/tree/master/lib>
- [20] SimpleScreenRecorder, Synchronizer.cpp. <https://github.com/MaartenBaert/ssr/blob/HEAD/src/AV/Output/Synchronizer.cpp>
- [21] FFmpeg devices documentation (x11grab, kmsgrab). <https://ffmpeg.org/ffmpeg-devices.html>
