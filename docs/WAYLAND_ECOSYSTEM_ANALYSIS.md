# Wayland Ecosystem Analysis

Research date: 2026-12-22. Facts come from the cited files. Nothing was tested on a running desktop.

## 1. Why capture is different on Wayland

An X11 client can ask the X server for the pixels of the root window. Wayland has no equivalent request in its core protocol. A client gets pixels in one of three ways:

1. **XDG Desktop Portal.** The application calls D-Bus, the desktop asks the user, and PipeWire delivers the frames [1].
2. **A capture protocol extension,** if the compositor implements it and exposes it to the client [2].
3. **A private desktop interface,** reserved for the desktop's own tools [3][4].

## 2. The portal path

### 2.1 Screenshot portal

The caller passes a parent window identifier and options. The result is the URI of an image file [5].

| Interface version | Capability | Evidence |
| --- | --- | --- |
| 2 | `interactive` hint | [6] |
| 3 | `target` option and `AvailableTargets` property: screen, window, area, active window | [7] |

Backends follow at different speeds:

| Backend | Observation in the inspected source | Evidence |
| --- | --- | --- |
| xapp | Maps targets to xfce4-screenshooter options; window selection is not advertised | [8] |
| wlr | Handles `interactive`; runs `grim`, with `slurp` for selection | [9] |
| hyprland | Declares version 2; runs `grim` and `slurp` | [10] |
| gnome | No occurrence of "target" in `screenshot.c` | [11] |
| kde | No occurrence of "target" in `screenshot.h` or `screenshot.cpp` | [12] |

**Analysis:** an application must read `AvailableTargets` at run time. When the property is missing, it should request an interactive screenshot, or take the full image and crop it.

### 2.2 ScreenCast portal

```mermaid
sequenceDiagram
    participant App
    participant Portal as XDG Desktop Portal
    participant Backend as Desktop backend
    participant PW as PipeWire
    App->>Portal: CreateSession
    App->>Portal: SelectSources
    App->>Portal: Start
    Portal->>Backend: Show the selection dialog
    Backend-->>Portal: Selected streams
    Portal-->>App: Node identifiers and restore token
    App->>Portal: OpenPipeWireRemote
    Portal-->>App: File descriptor
    App->>PW: Connect a stream
    PW-->>App: Video buffers
```

Points that matter for an implementation:

- Source types are a bitmask that includes monitors and windows [1]. **There is no region source type.** The client must crop.
- The cursor can be hidden, embedded in the frames, or sent as metadata [1].
- `persist_mode` and `restore_token` exist since version 4. A token works once, and each session returns a new one [1].
- Since version 6, a stream also carries a PipeWire serial, because node identifiers can be reused [1]. xdg-desktop-portal 1.18.4 documents version 5 [13], so clients need both code paths.
- The portal gives the client a restricted PipeWire connection through a file descriptor [14].

### 2.3 Audio

The ScreenCast interface describes video sources only [1]. System audio therefore needs a separate connection, for example through the PulseAudio API that PipeWire also supports [15].

### 2.4 Global shortcuts

The GlobalShortcuts portal lets an application register shortcuts [16]. Of the backend descriptions inspected, only GNOME, KDE, and Hyprland list it [17][18][19]. **Analysis:** on other desktops, a shortcut must be configured in the desktop itself and must start the application's command line.

## 3. Portal backends

| Backend | Screenshot | ScreenCast | GlobalShortcuts | Declared for | Evidence |
| --- | --- | --- | --- | --- | --- |
| gnome | Yes | Yes | Yes | GNOME | [17] |
| gtk | No | No | No | Generic fallback | [20] |
| kde | Yes | Yes | Yes | KDE | [18] |
| wlr | Yes | Yes | No | wlroots, Sway, Wayfire, river, Phosh, Hyprland | [21] |
| hyprland | Yes | Yes | Yes | Hyprland, Sway, Wayfire, river | [19] |
| xapp | Yes | **No** | No | Cinnamon, MATE, Xfce | [22] |
| lxqt | No | No | No | LXQt | [23] |
| cosmic | Yes | Yes | No | COSMIC | [24] |

Notes:

- The GNOME ScreenCast code handles monitor, window, and virtual sources [25]. The KDE header returns the same three types [26].
- The wlr ScreenCast code handles monitors and windows, and the build includes an `ext_image_copy` source file [27][28].
- A `portals.conf` file selects the backend for each desktop [29]. A wrong or missing file is a common cause of failure. The Flameshot guide documents the case for Sway [30].

## 4. Desktop environments

### 4.1 GNOME

- The Shell provides its own screenshot and screencast interface [3].
- The `org.gnome.Shell.Screenshot` D-Bus service accepts only the settings daemon and the GNOME portal backend [3]. Old tools that call it directly fail.
- Mutter 50 has no X11 backend [31].

### 4.2 KDE Plasma

- Spectacle uses the KWin `ScreenShot3` D-Bus interface, and KWin checks that the caller is authorized [32][33].
- KWin sends screencast streams through a private protocol with an explicit warning against use by regular clients [4].
- Third-party applications should use the KDE portal backend, which offers both interfaces [18].
- KDE announced Plasma 6.8 as Wayland-exclusive [34]. The 6.8 announcement page does not repeat that statement [35], and the packaging of 6.8 was not inspected.

### 4.3 Xfce

- The Wayland port is in progress. The project develops its own compositor, xfwl4, described as "somewhat usable but not stable yet" [36].
- xfce4-screenshooter supports Wayland, except for the active window [36].
- The xapp backend gives Xfce a Screenshot portal but no ScreenCast portal [22]. **Analysis:** portal video recording needs another backend, such as wlr on a wlroots compositor.

### 4.4 LXDE

`Not verified`. The project site did not answer on the research date. Treat LXDE as an X11 desktop to be tested.

### 4.5 LXQt

- The Wayland session supports labwc, Wayfire, KWin, Hyprland, niri, river, and Sway [37].
- The LXQt backend covers file selection, not capture [23]. Capture support therefore depends on the compositor's backend.

### 4.6 MATE

The xapp backend declares MATE and provides Screenshot only [22]. The state of a MATE Wayland session is `Not verified`. The latest release listed on the project site is MATE 1.28 [38].

### 4.7 Cinnamon

- Linux Mint 22.3 reports work on Wayland compatibility in the window manager, including keyboard layouts and input methods [39]. Whether Wayland is the default session is `Not verified`.
- The xapp backend lists Screenshot and no ScreenCast [22].

### 4.8 Budgie

Budgie 10.10 moved from X11 to Wayland and recommends a wlroots-based compositor, with labwc as the default. It uses the wlr backend for screenshots and screencasts [40].

### 4.9 Sway, Hyprland, and other compositors

| Compositor | Default backend | Notes | Evidence |
| --- | --- | --- | --- |
| Sway | wlr | Session variables must reach D-Bus | [30][41] |
| Hyprland | hyprland, then gtk | Supports window sharing | [42][43] |
| labwc | wlr | Any other backend as fallback | [44] |
| niri | gnome, then gtk | Uses the GNOME backend | [45] |
| Wayfire, river | wlr | Declared in the backend file | [21] |
| COSMIC | cosmic | Own backend | [24] |

## 5. Compatibility matrix

The matrix describes an ordinary third-party application on Wayland.

| Desktop | Portal screenshot | Portal screencast | Portal shortcuts | wlr-screencopy or ext-image-copy-capture |
| --- | --- | --- | --- | --- |
| GNOME | Fully supported | Fully supported | Fully supported | Not verified |
| KDE Plasma | Fully supported | Fully supported | Fully supported | Not verified |
| Xfce | Partially supported | Desktop-dependent | Unsupported | Desktop-dependent |
| LXDE | Unknown | Unknown | Unknown | Unknown |
| LXQt | Desktop-dependent | Desktop-dependent | Desktop-dependent | Desktop-dependent |
| MATE | Partially supported | Unknown | Unsupported | Unknown |
| Cinnamon | Partially supported | Unknown | Unsupported | Unknown |
| Budgie 10.10 | Fully supported | Fully supported | Unknown | Fully supported |
| Sway | Fully supported | Fully supported | Unsupported | Fully supported |
| Hyprland | Fully supported | Fully supported | Fully supported | Fully supported |

This matrix is derived from the backend declarations in section 3 and from the compositor list published by wl-screenrec [46]. "Partially supported" means that the installed backend decides which targets work.

## 6. Why a Sway tool can fail on GNOME or KDE

wf-recorder and similar tools do not use the portal. They look for a protocol in the Wayland registry. wf-recorder binds `zwlr_screencopy_manager_v1` and states that it targets compositors that support this protocol [47][48].

```mermaid
flowchart TB
    T[Tool starts] --> R[Read the Wayland registry]
    R --> Q{Capture protocol offered?}
    Q -->|Yes: Sway, labwc| C[Copy frames directly]
    Q -->|No| N[Tool stops]
    N --> P[A portal client can still ask through D-Bus]
    P --> B[Desktop backend and PipeWire]
```

- wlroots compositors provide the protocol because the library implements it [49].
- GNOME and KDE direct third-party applications to their portal backends [17][18]. The compositor list published by wl-screenrec names neither Mutter nor KWin [46].
- The opposite also happens. A portal application fails on Sway if no portal backend is installed or if the session variables are not exported [30].

## 7. Protocol transition

| Aspect | wlr-screencopy-unstable-v1 | ext-image-copy-capture-v1 |
| --- | --- | --- |
| Status | Deprecated [50] | Testing phase [2] |
| Sources | Outputs, and regions of outputs | Outputs and toplevels through a source object [51] |
| Cursor | Drawn into the frame on request | Drawn, or captured in a separate cursor session [2] |
| Compositor side | wlroots family | wlroots since 0.19.0 [49] |
| Client examples | wf-recorder [48], ScreenGrab [52] | grim [53], wl-screenrec [46], xfce4-screenshooter [54] |

The Xfce project expects to drop the older protocol [36].

## 8. Consequences for the application

1. Make the portal the default on Wayland.
2. Detect capabilities at run time: interface version, source types, cursor modes, and screenshot targets.
3. Explain missing backends in plain language. Name the package that is probably missing.
4. Offer `ext-image-copy-capture-v1` as the second choice after the portal, and `wlr-screencopy` only as its fallback on older compositors.
5. Never detect the display server from the Qt platform alone. Spectacle also checks `XDG_SESSION_TYPE`, because it can run under Xwayland [55].
6. Implement region recording as a client-side crop.

See [Capture backends](CAPTURE_BACKENDS.md) for the implementation and the [X11 analysis](X11_ECOSYSTEM_ANALYSIS.md) for the other platform.

## References

- [1] XDG Desktop Portal: ScreenCast. <https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.ScreenCast.html>
- [2] ext-image-copy-capture-v1 protocol. <https://gitlab.freedesktop.org/wayland/wayland-protocols/-/blob/main/staging/ext-image-copy-capture/ext-image-copy-capture-v1.xml>
- [3] GNOME Shell, js/ui/screenshot.js. <https://gitlab.gnome.org/GNOME/gnome-shell/-/blob/main/js/ui/screenshot.js>
- [4] zkde_screencast_unstable_v1 protocol. <https://invent.kde.org/libraries/plasma-wayland-protocols/-/blob/master/src/protocols/zkde-screencast-unstable-v1.xml>
- [5] XDG Desktop Portal: Screenshot. <https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.Screenshot.html>
- [6] xdg-desktop-portal 1.18.4, Screenshot.xml (version 2). <https://github.com/flatpak/xdg-desktop-portal/blob/1.18.4/data/org.freedesktop.portal.Screenshot.xml>
- [7] xdg-desktop-portal 1.22.0, Screenshot.xml (version 3). <https://github.com/flatpak/xdg-desktop-portal/blob/1.22.0/data/org.freedesktop.portal.Screenshot.xml>
- [8] xdg-desktop-portal-xapp, screenshot.c. <https://github.com/linuxmint/xdg-desktop-portal-xapp/blob/HEAD/src/screenshot.c>
- [9] xdg-desktop-portal-wlr, screenshot.c. <https://github.com/emersion/xdg-desktop-portal-wlr/blob/HEAD/src/screenshot/screenshot.c>
- [10] xdg-desktop-portal-hyprland, Screenshot.cpp. <https://github.com/hyprwm/xdg-desktop-portal-hyprland/blob/HEAD/src/portals/Screenshot.cpp>
- [11] xdg-desktop-portal-gnome, screenshot.c. <https://gitlab.gnome.org/GNOME/xdg-desktop-portal-gnome/-/blob/main/src/screenshot.c>
- [12] xdg-desktop-portal-kde, screenshot.h. <https://invent.kde.org/plasma/xdg-desktop-portal-kde/-/blob/master/src/screenshot.h>
- [13] xdg-desktop-portal 1.18.4, ScreenCast.xml (version 5). <https://github.com/flatpak/xdg-desktop-portal/blob/1.18.4/data/org.freedesktop.portal.ScreenCast.xml>
- [14] PipeWire: Portal Access Control. <https://docs.pipewire.org/page_portal.html>
- [15] PipeWire README. <https://gitlab.freedesktop.org/pipewire/pipewire/-/blob/master/README.md>
- [16] XDG Desktop Portal: GlobalShortcuts. <https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.GlobalShortcuts.html>
- [17] xdg-desktop-portal-gnome, src/meson.build (interfaces). <https://gitlab.gnome.org/GNOME/xdg-desktop-portal-gnome/-/blob/main/src/meson.build>
- [18] xdg-desktop-portal-kde, kde.portal. <https://invent.kde.org/plasma/xdg-desktop-portal-kde/-/blob/master/data/kde.portal>
- [19] xdg-desktop-portal-hyprland, hyprland.portal. <https://github.com/hyprwm/xdg-desktop-portal-hyprland/blob/HEAD/hyprland.portal>
- [20] xdg-desktop-portal-gtk, gtk.portal.in. <https://github.com/flatpak/xdg-desktop-portal-gtk/blob/HEAD/data/gtk.portal.in>
- [21] xdg-desktop-portal-wlr, wlr.portal. <https://github.com/emersion/xdg-desktop-portal-wlr/blob/HEAD/wlr.portal>
- [22] xdg-desktop-portal-xapp, xapp.portal. <https://github.com/linuxmint/xdg-desktop-portal-xapp/blob/HEAD/data/xapp.portal>
- [23] xdg-desktop-portal-lxqt, lxqt.portal. <https://github.com/lxqt/xdg-desktop-portal-lxqt/blob/HEAD/data/lxqt.portal>
- [24] xdg-desktop-portal-cosmic, cosmic.portal. <https://github.com/pop-os/xdg-desktop-portal-cosmic/blob/HEAD/data/cosmic.portal>
- [25] xdg-desktop-portal-gnome, screencast.c. <https://gitlab.gnome.org/GNOME/xdg-desktop-portal-gnome/-/blob/main/src/screencast.c>
- [26] xdg-desktop-portal-kde, screencast.h. <https://invent.kde.org/plasma/xdg-desktop-portal-kde/-/blob/master/src/screencast.h>
- [27] xdg-desktop-portal-wlr, screencast.c. <https://github.com/emersion/xdg-desktop-portal-wlr/blob/HEAD/src/screencast/screencast.c>
- [28] xdg-desktop-portal-wlr, meson.build. <https://github.com/emersion/xdg-desktop-portal-wlr/blob/HEAD/meson.build>
- [29] XDG Desktop Portal: portals.conf. <https://flatpak.github.io/xdg-desktop-portal/docs/portals.conf.html>
- [30] Flameshot, Hyprland/Sway/wlroots usage guide. <https://github.com/flameshot-org/flameshot/blob/HEAD/docs/UsageHyprlandSwayWlroots.md>
- [31] Mutter NEWS (X11 backend disabled in 49, dropped in 50.alpha). <https://gitlab.gnome.org/GNOME/mutter/-/blob/main/NEWS>
- [32] KDE Spectacle, ImagePlatformKWin.cpp. <https://invent.kde.org/plasma/spectacle/-/blob/master/src/Platforms/ImagePlatformKWin.cpp>
- [33] KDE Spectacle README. <https://invent.kde.org/plasma/spectacle/-/blob/master/README.md>
- [34] KDE blog: Going all-in on a Wayland future. <https://blogs.kde.org/2025/11/26/going-all-in-on-a-wayland-future/>
- [35] KDE Plasma 6.8 announcement. <https://kde.org/announcements/plasma/6/6.8.0/>
- [36] Xfce Wayland development roadmap. <https://wiki.xfce.org/releng/wayland_roadmap>
- [37] lxqt-wayland-session README. <https://github.com/lxqt/lxqt-wayland-session/blob/HEAD/README.md>
- [38] MATE Desktop site. <https://mate-desktop.org/>
- [39] Linux Mint 22.3 "Zena" new features. <https://www.linuxmint.com/rel_zena_whatsnew.php>
- [40] Budgie 10.10 release announcement. <https://buddiesofbudgie.org/blog/budgie-10-10-released>
- [41] xdg-desktop-portal-wlr README. <https://github.com/emersion/xdg-desktop-portal-wlr/blob/HEAD/README.md>
- [42] Hyprland, hyprland-portals.conf. <https://github.com/hyprwm/Hyprland/blob/HEAD/assets/hyprland-portals.conf>
- [43] xdg-desktop-portal-hyprland, Screencopy.cpp. <https://github.com/hyprwm/xdg-desktop-portal-hyprland/blob/HEAD/src/portals/Screencopy.cpp>
- [44] labwc, labwc-portals.conf. <https://github.com/labwc/labwc/blob/HEAD/data/labwc-portals.conf>
- [45] niri, niri-portals.conf. <https://github.com/niri-wm/niri/blob/HEAD/resources/niri-portals.conf>
- [46] wl-screenrec README. <https://github.com/rosalyntg/wl-screenrec/blob/HEAD/README.md>
- [47] wf-recorder README. <https://github.com/ammen99/wf-recorder/blob/HEAD/README.md>
- [48] wf-recorder, src/main.cpp. <https://github.com/ammen99/wf-recorder/blob/HEAD/src/main.cpp>
- [49] wlroots 0.19.0 release notes. <https://gitlab.freedesktop.org/wlroots/wlroots/-/releases/0.19.0>
- [50] wlr-screencopy-unstable-v1 protocol (deprecated). <https://gitlab.freedesktop.org/wlroots/wlr-protocols/-/blob/master/unstable/wlr-screencopy-unstable-v1.xml>
- [51] ext-image-capture-source-v1 protocol. <https://gitlab.freedesktop.org/wayland/wayland-protocols/-/blob/main/staging/ext-image-capture-source/ext-image-capture-source-v1.xml>
- [52] ScreenGrab README. <https://github.com/lxqt/screengrab/blob/HEAD/README.md>
- [53] grim, main.c. <https://gitlab.freedesktop.org/emersion/grim/-/blob/master/main.c>
- [54] xfce4-screenshooter NEWS. <https://gitlab.xfce.org/apps/xfce4-screenshooter/-/blob/master/NEWS>
- [55] KDE Spectacle, PlatformLoader.cpp. <https://invent.kde.org/plasma/spectacle/-/blob/master/src/Platforms/PlatformLoader.cpp>
