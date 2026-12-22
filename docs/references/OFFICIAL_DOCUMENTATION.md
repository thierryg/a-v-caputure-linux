# Official Documentation

Primary sources used in the research, grouped by topic. All were fetched on 2026-12-22. Application sources are listed at the end of each analysis document. Repositories are in [REPOSITORIES.md](REPOSITORIES.md).

## Portals

| Document | URL |
| --- | --- |
| XDG Desktop Portal: Screenshot | <https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.Screenshot.html> |
| XDG Desktop Portal: ScreenCast | <https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.ScreenCast.html> |
| XDG Desktop Portal: GlobalShortcuts | <https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.GlobalShortcuts.html> |
| XDG Desktop Portal: portals.conf | <https://flatpak.github.io/xdg-desktop-portal/docs/portals.conf.html> |
| xdg-desktop-portal 1.18.4, Screenshot.xml (version 2) | <https://github.com/flatpak/xdg-desktop-portal/blob/1.18.4/data/org.freedesktop.portal.Screenshot.xml> |
| xdg-desktop-portal 1.22.0, Screenshot.xml (version 3) | <https://github.com/flatpak/xdg-desktop-portal/blob/1.22.0/data/org.freedesktop.portal.Screenshot.xml> |
| xdg-desktop-portal 1.18.4, ScreenCast.xml (version 5) | <https://github.com/flatpak/xdg-desktop-portal/blob/1.18.4/data/org.freedesktop.portal.ScreenCast.xml> |

## Portal backends

| Document | URL |
| --- | --- |
| xdg-desktop-portal-gnome, src/meson.build (interfaces) | <https://gitlab.gnome.org/GNOME/xdg-desktop-portal-gnome/-/blob/main/src/meson.build> |
| xdg-desktop-portal-gnome, screencast.c | <https://gitlab.gnome.org/GNOME/xdg-desktop-portal-gnome/-/blob/main/src/screencast.c> |
| xdg-desktop-portal-gnome, screenshot.c | <https://gitlab.gnome.org/GNOME/xdg-desktop-portal-gnome/-/blob/main/src/screenshot.c> |
| gnome-session, gnome-portals.conf | <https://gitlab.gnome.org/GNOME/gnome-session/-/blob/main/data/gnome-portals.conf> |
| xdg-desktop-portal-gtk, gtk.portal.in | <https://github.com/flatpak/xdg-desktop-portal-gtk/blob/HEAD/data/gtk.portal.in> |
| xdg-desktop-portal-kde, kde.portal | <https://invent.kde.org/plasma/xdg-desktop-portal-kde/-/blob/master/data/kde.portal> |
| xdg-desktop-portal-kde, screencast.h | <https://invent.kde.org/plasma/xdg-desktop-portal-kde/-/blob/master/src/screencast.h> |
| xdg-desktop-portal-kde, screenshot.h | <https://invent.kde.org/plasma/xdg-desktop-portal-kde/-/blob/master/src/screenshot.h> |
| xdg-desktop-portal-wlr, wlr.portal | <https://github.com/emersion/xdg-desktop-portal-wlr/blob/HEAD/wlr.portal> |
| xdg-desktop-portal-wlr README | <https://github.com/emersion/xdg-desktop-portal-wlr/blob/HEAD/README.md> |
| xdg-desktop-portal-wlr, screencast.c | <https://github.com/emersion/xdg-desktop-portal-wlr/blob/HEAD/src/screencast/screencast.c> |
| xdg-desktop-portal-wlr, screenshot.c | <https://github.com/emersion/xdg-desktop-portal-wlr/blob/HEAD/src/screenshot/screenshot.c> |
| xdg-desktop-portal-hyprland, hyprland.portal | <https://github.com/hyprwm/xdg-desktop-portal-hyprland/blob/HEAD/hyprland.portal> |
| xdg-desktop-portal-hyprland, Screenshot.cpp | <https://github.com/hyprwm/xdg-desktop-portal-hyprland/blob/HEAD/src/portals/Screenshot.cpp> |
| xdg-desktop-portal-hyprland, Screencopy.cpp | <https://github.com/hyprwm/xdg-desktop-portal-hyprland/blob/HEAD/src/portals/Screencopy.cpp> |
| xdg-desktop-portal-xapp, xapp.portal | <https://github.com/linuxmint/xdg-desktop-portal-xapp/blob/HEAD/data/xapp.portal> |
| xdg-desktop-portal-xapp, screenshot.c | <https://github.com/linuxmint/xdg-desktop-portal-xapp/blob/HEAD/src/screenshot.c> |
| xdg-desktop-portal-lxqt, lxqt.portal | <https://github.com/lxqt/xdg-desktop-portal-lxqt/blob/HEAD/data/lxqt.portal> |
| xdg-desktop-portal-cosmic, cosmic.portal | <https://github.com/pop-os/xdg-desktop-portal-cosmic/blob/HEAD/data/cosmic.portal> |
| labwc, labwc-portals.conf | <https://github.com/labwc/labwc/blob/HEAD/data/labwc-portals.conf> |
| niri, niri-portals.conf | <https://github.com/niri-wm/niri/blob/HEAD/resources/niri-portals.conf> |
| Hyprland, hyprland-portals.conf | <https://github.com/hyprwm/Hyprland/blob/HEAD/assets/hyprland-portals.conf> |

## Wayland protocols and compositors

| Document | URL |
| --- | --- |
| ext-image-copy-capture-v1 protocol | <https://gitlab.freedesktop.org/wayland/wayland-protocols/-/blob/main/staging/ext-image-copy-capture/ext-image-copy-capture-v1.xml> |
| ext-image-capture-source-v1 protocol | <https://gitlab.freedesktop.org/wayland/wayland-protocols/-/blob/main/staging/ext-image-capture-source/ext-image-capture-source-v1.xml> |
| wlr-screencopy-unstable-v1 protocol (deprecated) | <https://gitlab.freedesktop.org/wlroots/wlr-protocols/-/blob/master/unstable/wlr-screencopy-unstable-v1.xml> |
| zkde_screencast_unstable_v1 protocol | <https://invent.kde.org/libraries/plasma-wayland-protocols/-/blob/master/src/protocols/zkde-screencast-unstable-v1.xml> |
| wlroots README | <https://gitlab.freedesktop.org/wlroots/wlroots/-/blob/master/README.md> |
| wlroots 0.19.0 release notes | <https://gitlab.freedesktop.org/wlroots/wlroots/-/releases/0.19.0> |
| Mutter NEWS (X11 backend disabled in 49, dropped in 50.alpha) | <https://gitlab.gnome.org/GNOME/mutter/-/blob/main/NEWS> |

## X11

| Document | URL |
| --- | --- |
| MIT-SHM: The MIT Shared Memory Extension | <https://www.x.org/releases/current/doc/xextproto/shm.html> |
| X Composite extension protocol | <https://gitlab.freedesktop.org/xorg/proto/xorgproto/-/blob/master/compositeproto.txt> |
| X Damage extension protocol | <https://gitlab.freedesktop.org/xorg/proto/xorgproto/-/blob/master/damageproto.txt> |
| X Fixes extension protocol | <https://gitlab.freedesktop.org/xorg/proto/xorgproto/-/blob/master/fixesproto.txt> |
| XCB project site | <https://xcb.freedesktop.org/> |

## PipeWire and PulseAudio

| Document | URL |
| --- | --- |
| PipeWire README | <https://gitlab.freedesktop.org/pipewire/pipewire/-/blob/master/README.md> |
| PipeWire: Streams | <https://docs.pipewire.org/page_streams.html> |
| PipeWire: DMA-BUF Sharing (documentation source) | <https://gitlab.freedesktop.org/pipewire/pipewire/-/blob/master/doc/dox/internals/dma-buf.dox> |
| PipeWire: Portal Access Control | <https://docs.pipewire.org/page_portal.html> |
| PulseAudio client API overview | <https://www.freedesktop.org/software/pulseaudio/doxygen/index.html> |

## FFmpeg and GStreamer

| Document | URL |
| --- | --- |
| FFmpeg send/receive encoding API | <https://ffmpeg.org/doxygen/trunk/group__lavc__encdec.html> |
| FFmpeg devices documentation (x11grab, kmsgrab) | <https://ffmpeg.org/ffmpeg-devices.html> |
| FFmpeg download page (stable releases) | <https://ffmpeg.org/download.html> |
| FFmpeg License and Legal Considerations | <https://ffmpeg.org/legal.html> |
| FFmpeg LICENSE.md | <https://github.com/FFmpeg/FFmpeg/blob/HEAD/LICENSE.md> |
| GStreamer clocks and synchronization | <https://gstreamer.freedesktop.org/documentation/application-development/advanced/clocks.html> |
| GStreamer ximagesrc | <https://gstreamer.freedesktop.org/documentation/ximagesrc/index.html> |
| GStreamer licensing advisory | <https://gstreamer.freedesktop.org/documentation/frequently-asked-questions/licensing.html> |

## Qt and languages

| Document | URL |
| --- | --- |
| Qt D-Bus | <https://doc.qt.io/qt-6/qtdbus-index.html> |
| Qt for Linux: supported platforms | <https://doc.qt.io/qt-6/linux.html> |
| Qt licensing | <https://doc.qt.io/qt-6/licensing.html> |
| Qt for Python | <https://doc.qt.io/qtforpython-6/> |
| C++ Core Guidelines (P.8, R.1, R.3, CP.2, CP.20, E.6, CPL.3) | <https://isocpp.github.io/CppCoreGuidelines/CppCoreGuidelines> |
| The Rust Programming Language: Ownership | <https://doc.rust-lang.org/book/ch04-00-understanding-ownership.html> |
| The Rustonomicon: Foreign Function Interface | <https://doc.rust-lang.org/nomicon/ffi.html> |
| pipewire-rs README | <https://gitlab.freedesktop.org/pipewire/pipewire-rs/-/blob/main/README.md> |
| wayland-rs README | <https://github.com/Smithay/wayland-rs/blob/HEAD/README.md> |
| CXX-Qt README | <https://github.com/KDAB/cxx-qt/blob/HEAD/README.md> |
| ASHPD README | <https://github.com/bilelmoussaoui/ashpd/blob/HEAD/README.md> |
| Python threading documentation (GIL) | <https://docs.python.org/3/library/threading.html> |

## Desktop environments

| Document | URL |
| --- | --- |
| KDE blog: Going all-in on a Wayland future | <https://blogs.kde.org/2025/11/26/going-all-in-on-a-wayland-future/> |
| KDE Plasma 6.8 announcement | <https://kde.org/announcements/plasma/6/6.8.0/> |
| Xfce Wayland development roadmap | <https://wiki.xfce.org/releng/wayland_roadmap> |
| lxqt-wayland-session README | <https://github.com/lxqt/lxqt-wayland-session/blob/HEAD/README.md> |
| Budgie 10.10 release announcement | <https://buddiesofbudgie.org/blog/budgie-10-10-released> |
| Linux Mint 22.3 "Zena" new features | <https://www.linuxmint.com/rel_zena_whatsnew.php> |
| MATE Desktop site | <https://mate-desktop.org/> |

## Licenses

| Document | URL |
| --- | --- |
| GNU GPL FAQ | <https://www.gnu.org/licenses/gpl-faq.html> |
| GNU license list | <https://www.gnu.org/licenses/license-list.html> |
| GNU LGPL version 2.1 | <https://www.gnu.org/licenses/old-licenses/lgpl-2.1.html> |
| PipeWire COPYING | <https://gitlab.freedesktop.org/pipewire/pipewire/-/blob/master/COPYING> |
| libxcb COPYING | <https://gitlab.freedesktop.org/xorg/lib/libxcb/-/blob/master/COPYING> |
| PulseAudio LICENSE | <https://gitlab.freedesktop.org/pulseaudio/pulseaudio/-/blob/master/LICENSE> |
| libpng LICENSE | <https://github.com/pnggroup/libpng/blob/libpng16/LICENSE> |
| libjpeg-turbo LICENSE.md | <https://github.com/libjpeg-turbo/libjpeg-turbo/blob/HEAD/LICENSE.md> |
| libtiff LICENSE.md | <https://gitlab.com/libtiff/libtiff/-/blob/master/LICENSE.md> |
| libwebp COPYING | <https://github.com/webmproject/libwebp/blob/HEAD/COPYING> |
| libavif LICENSE | <https://github.com/AOMediaCodec/libavif/blob/HEAD/LICENSE> |
| GoogleTest LICENSE | <https://github.com/google/googletest/blob/HEAD/LICENSE> |
| x264 COPYING | <https://code.videolan.org/videolan/x264/-/blob/master/COPYING> |
| x265 COPYING | <https://bitbucket.org/multicoreware/x265_git/src/master/COPYING> |
