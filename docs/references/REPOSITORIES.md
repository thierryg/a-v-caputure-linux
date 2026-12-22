# Repositories

This page lists the repositories used in the research. The tables are generated.

- Snapshot date: 2026-12-22. The exact time of each record is in `repositories.json`.
- Generator: `scripts/collect-repo-metadata.py`
- Hosts: github.com, gitlab.gnome.org, gitlab.freedesktop.org, gitlab.xfce.org, and invent.kde.org

## How to read the tables

| Column | Notes |
| --- | --- |
| Latest release/tag | GitHub: latest published release, or else the first tag in the tag feed. GitLab: most recently updated tag, which can belong to an older stable branch |
| Release date | GitHub: feed date. GitLab: date of the tagged commit |
| Last commit | Last commit on the default branch |
| Archived | GitLab hosts often hide this value from anonymous users; it then shows "Unknown" |
| Open issues | GitHub counts issues **and** pull requests together |
| Languages | GitHub shows the main language only, unless the script runs with `--languages` or a token |
| License (API-detected) | Automatic detection; `NOASSERTION` means "not classified". Read the license file before any legal decision |

Known effects of these rules:

- GNOME Shell: the most recently updated tag is 50.7. The newest stable tag is 51.2, dated 2026-11-27.
- FFmpeg: the newest tag by date belongs to the 5.1 branch. The newest stable release is 9.1, dated 2026-11-20, according to <https://ffmpeg.org/download.html>.
- FFmpeg on GitHub is a mirror, so its issue count has no meaning.

## Repositories outside the generated tables

| Project | Repository | Reason | Facts verified by hand |
| --- | --- | --- | --- |
| GPU Screen Recorder | <https://git.dec05eba.com/gpu-screen-recorder/> | cgit host without an API | Version 6.2.4 in `meson.build`; license GPL-3.0-only. Commit dates: not verified |
| Wayfarer (active) | <https://codeberg.org/stronnag/wayfarer> | Moved from GitHub to Codeberg | Tag 1.4.0 (2025-10-09); last commit 2026-03-01; 1 open issue |

## Changed locations

| Project | Old location | Current location |
| --- | --- | --- |
| Satty | `gabm/Satty` | <https://github.com/Satty-org/Satty> |
| wl-screenrec | `russelltg/wl-screenrec` | <https://github.com/rosalyntg/wl-screenrec> |
| Wayfarer | <https://github.com/stronnag/wayfarer> (archived) | <https://codeberg.org/stronnag/wayfarer> |
| gnome-screenshot | `GNOME/gnome-screenshot` | <https://gitlab.gnome.org/Archive/gnome-screenshot> |
| vokoscreen | <https://github.com/vkohaupt/vokoscreen> | <https://github.com/vkohaupt/vokoscreenNG> |

## Projects with several repositories

- **recordMyDesktop:** the table shows `Enselic/recordmydesktop`. Its README calls it the official repository and mentions a second one, `recordmydesktop/recordmydesktop`.
- **Kazam:** the table shows the fork `niknah/kazam`. The README names Launchpad as the home of the original project, which was not examined.

## Generated tables

<!-- BEGIN GENERATED: collect-repo-metadata.py -->

### Screenshot: activity

| Project | Latest release/tag | Release date | Last commit | Archived | Open issues |
| --- | --- | --- | --- | --- | --- |
| [Flameshot](https://github.com/flameshot-org/flameshot) | v15.0.0 | 2026-12-16 | 2026-12-19 | No | 776 |
| [KDE Spectacle](https://invent.kde.org/plasma/spectacle) | v6.8.4 | 2026-12-01 | 2026-12-22 | Unknown | Unknown |
| [gnome-screenshot](https://gitlab.gnome.org/Archive/gnome-screenshot) | 41.0 | 2021-11-14 | 2025-12-24 | Unknown | Unknown |
| [GNOME Shell](https://gitlab.gnome.org/GNOME/gnome-shell) | 50.7 | 2026-12-04 | 2026-12-21 | Unknown | Unknown |
| [ScreenGrab](https://github.com/lxqt/screengrab) | 3.3.0 | 2026-11-04 | 2026-12-22 | No | 16 |
| [xfce4-screenshooter](https://gitlab.xfce.org/apps/xfce4-screenshooter) | xfce4-screenshooter-1.11.4 | 2026-12-03 | 2026-12-22 | Unknown | Unknown |
| [Shutter](https://github.com/shutter-project/shutter) | v0.99.7 | 2026-05-11 | 2026-08-25 | No | 318 |
| [Ksnip](https://github.com/ksnip/ksnip) | v1.10.1 | 2023-03-15 | 2026-12-22 | No | 345 |
| [HotShots](https://github.com/obiwankennedy/HotShots) | None | None | 2021-03-11 | No | 10 |
| [gscreenshot](https://github.com/thenaterhood/gscreenshot) | v3.11.1 | 2026-04-21 | 2026-12-17 | No | 3 |
| [scrot](https://github.com/resurrecting-open-source-projects/scrot) | 2.0.0 | 2026-03-17 | 2026-10-16 | No | 17 |
| [maim](https://github.com/naelstrof/maim) | v5.8.2 | 2026-06-19 | 2026-05-28 | No | 57 |
| [xwd](https://gitlab.freedesktop.org/xorg/app/xwd) | xwd-1.0.10 | 2026-07-11 | 2026-07-11 | Unknown | Unknown |
| [Satty](https://github.com/Satty-org/Satty) | v0.23.1 | 2026-12-21 | 2026-12-21 | No | 80 |

### Screenshot: identity

| Project | Host | Default branch | Languages | License (API-detected) |
| --- | --- | --- | --- | --- |
| Flameshot | github.com | master | C++ | GPL-3.0 |
| KDE Spectacle | invent.kde.org | master | C++ 70.0%, QML 22.5%, CMake 6.9%, C 0.4% | Other |
| gnome-screenshot | gitlab.gnome.org | master | C 93.7%, Meson 4.1%, Roff Manpage 1.9%, Shell 0.3% | GNU General Public License v2.0 or later |
| GNOME Shell | gitlab.gnome.org | main | JavaScript 50.5%, C 45.6%, SCSS 2.1%, Meson 0.7% | GNU General Public License v2.0 or later |
| ScreenGrab | github.com | master | C++ | GPL-2.0 |
| xfce4-screenshooter | gitlab.xfce.org | master | C 93.7%, Meson 5.0%, Shell 1.3% | GNU General Public License v2.0 or later |
| Shutter | github.com | master | Perl | GPL-3.0 |
| Ksnip | github.com | master | C++ | GPL-3.0 |
| HotShots | github.com | master | C++ | GPL-2.0 |
| gscreenshot | github.com | dev | Python | GPL-2.0 |
| scrot | github.com | master | C | NOASSERTION |
| maim | github.com | master | C++ | NOASSERTION |
| xwd | gitlab.freedesktop.org | master | C 94.1%, Meson 2.4%, M4Sugar 1.9%, Makefile 1.4% | MIT Open Group variant |
| Satty | github.com | main | Rust | MPL-2.0 |

### Recorder: activity

| Project | Latest release/tag | Release date | Last commit | Archived | Open issues |
| --- | --- | --- | --- | --- | --- |
| [OBS Studio](https://github.com/obsproject/obs-studio) | 33.0.3 | 2026-11-22 | 2026-12-18 | No | 1224 |
| [Kooha](https://github.com/SeaDve/Kooha) | v2.3.2 | 2026-06-05 | 2026-12-17 | No | 100 |
| [vokoscreenNG](https://github.com/vkohaupt/vokoscreenNG) | 4.11.0 | 2026-10-02 | 2026-12-21 | No | 171 |
| [vokoscreen](https://github.com/vkohaupt/vokoscreen) | None | None | 2021-01-17 | No | 0 |
| [SimpleScreenRecorder](https://github.com/MaartenBaert/ssr) | 0.4.4 | 2021-05-24 | 2026-08-14 | No | 531 |
| [wf-recorder](https://github.com/ammen99/wf-recorder) | v0.6.0 | 2025-10-17 | 2026-12-19 | No | 60 |
| [wl-screenrec](https://github.com/rosalyntg/wl-screenrec) | v0.3.3 | 2026-12-12 | 2026-12-12 | No | 29 |
| [Wayfarer](https://github.com/stronnag/wayfarer) | 1.4.0 | 2025-10-10 | 2025-10-25 | Yes | 1 |
| [Green Recorder](https://github.com/mhsabbagh/green-recorder) | 3.2.2 | 2019-03-17 | 2019-08-03 | Yes | 24 |
| [Peek](https://github.com/phw/peek) | 1.5.1 | 2020-02-19 | 2025-09-24 | Yes | 5 |
| [recordMyDesktop](https://github.com/Enselic/recordmydesktop) | v0.4.0 | 2021-04-05 | 2023-05-09 | No | 16 |
| [Kazam](https://github.com/niknah/kazam) | v1.4.4 | 2021-03-19 | 2025-01-02 | No | 0 |

### Recorder: identity

| Project | Host | Default branch | Languages | License (API-detected) |
| --- | --- | --- | --- | --- |
| OBS Studio | github.com | master | C | GPL-2.0 |
| Kooha | github.com | main | Rust | GPL-3.0 |
| vokoscreenNG | github.com | 3.0 | C++ | GPL-2.0 |
| vokoscreen | github.com | main | Unknown | Unknown |
| SimpleScreenRecorder | github.com | master | C++ | GPL-3.0 |
| wf-recorder | github.com | master | C++ | MIT |
| wl-screenrec | github.com | main | Rust | Apache-2.0 |
| Wayfarer | github.com | master | Vala | GPL-3.0 |
| Green Recorder | github.com | master | Python | GPL-3.0 |
| Peek | github.com | main | Vala | GPL-3.0 |
| recordMyDesktop | github.com | main | C | Unknown |
| Kazam | github.com | master | Python | GPL-3.0 |

### Low level: activity

| Project | Latest release/tag | Release date | Last commit | Archived | Open issues |
| --- | --- | --- | --- | --- | --- |
| [grim](https://gitlab.freedesktop.org/emersion/grim) | v1.5.0 | 2025-07-06 | 2026-09-10 | Unknown | Unknown |
| [slurp](https://github.com/emersion/slurp) | v1.5.0 | 2023-12-14 | 2026-05-10 | No | 58 |
| [wlroots](https://gitlab.freedesktop.org/wlroots/wlroots) | 0.20.3 | 2026-12-15 | 2026-12-22 | Unknown | Unknown |
| [Xlib (libX11)](https://gitlab.freedesktop.org/xorg/lib/libx11) | libX11-1.8.14 | 2026-10-16 | 2026-11-19 | Unknown | Unknown |
| [XCB (libxcb)](https://gitlab.freedesktop.org/xorg/lib/libxcb) | libxcb-1.17.0 | 2024-04-15 | 2026-11-11 | Unknown | Unknown |
| [XShm client (libXext)](https://gitlab.freedesktop.org/xorg/lib/libxext) | libXext-1.3.7 | 2026-01-25 | 2026-11-26 | Unknown | Unknown |
| [XComposite](https://gitlab.freedesktop.org/xorg/lib/libxcomposite) | libXcomposite-0.4.7 | 2026-01-25 | 2026-11-23 | Unknown | Unknown |
| [XDamage](https://gitlab.freedesktop.org/xorg/lib/libxdamage) | libXdamage-1.1.7 | 2026-01-25 | 2026-11-23 | Unknown | Unknown |
| [XFixes](https://gitlab.freedesktop.org/xorg/lib/libxfixes) | libXfixes-6.0.2 | 2025-09-01 | 2026-11-23 | Unknown | Unknown |
| [PipeWire](https://gitlab.freedesktop.org/pipewire/pipewire) | 1.6.12 | 2026-11-26 | 2026-12-22 | Unknown | Unknown |
| [wayland-protocols](https://gitlab.freedesktop.org/wayland/wayland-protocols) | 1.50 | 2026-10-29 | 2026-12-10 | Unknown | Unknown |
| [GStreamer](https://gitlab.freedesktop.org/gstreamer/gstreamer) | 1.28.10 | 2026-12-10 | 2026-12-22 | Unknown | Unknown |
| [FFmpeg (mirror)](https://github.com/FFmpeg/FFmpeg) | n5.1.11 | 2026-12-04 | 2026-12-22 | No | 3 |

### Low level: identity

| Project | Host | Default branch | Languages | License (API-detected) |
| --- | --- | --- | --- | --- |
| grim | gitlab.freedesktop.org | master | C 92.1%, Meson 5.7%, fish 1.2%, Shell 1.1% | MIT License |
| slurp | github.com | master | C | MIT |
| wlroots | gitlab.freedesktop.org | master | C 98.7%, Meson 0.9%, GLSL 0.2%, Shell 0.1% | MIT License |
| Xlib (libX11) | gitlab.freedesktop.org | master | C 98.7%, Makefile 0.6%, M4Sugar 0.3%, Perl 0.3% | BSD 1-Clause License |
| XCB (libxcb) | gitlab.freedesktop.org | master | C 48.0%, Python 42.6%, M4Sugar 4.0%, Makefile 3.5% | X11 License Distribution Modification Variant |
| XShm client (libXext) | gitlab.freedesktop.org | master | C 96.1%, M4 2.2%, Makefile 1.0%, M4Sugar 0.6% | MIT Open Group variant |
| XComposite | gitlab.freedesktop.org | master | C 62.2%, Meson 17.1%, Makefile 9.8%, M4Sugar 9.7% | MIT License |
| XDamage | gitlab.freedesktop.org | master | C 66.0%, Meson 13.9%, M4Sugar 10.8%, Makefile 7.8% | Other |
| XFixes | gitlab.freedesktop.org | master | C 85.5%, Meson 6.3%, M4Sugar 4.4%, Makefile 3.2% | MIT License |
| PipeWire | gitlab.freedesktop.org | master | C 97.6%, Meson 1.2%, C++ 0.9%, Python 0.2% | MIT License |
| wayland-protocols | gitlab.freedesktop.org | main | Meson 91.3%, Shell 5.3%, Python 3.3% | MIT License |
| GStreamer | gitlab.freedesktop.org | main | C 78.5%, C++ 11.6%, C# 4.5%, Python 1.7% | GNU Lesser General Public License v2.1 only |
| FFmpeg (mirror) | github.com | master | C | NOASSERTION |

### Portal: activity

| Project | Latest release/tag | Release date | Last commit | Archived | Open issues |
| --- | --- | --- | --- | --- | --- |
| [xdg-desktop-portal](https://github.com/flatpak/xdg-desktop-portal) | 1.22.2 | 2026-12-16 | 2026-12-18 | No | 260 |
| [xdg-desktop-portal-gnome](https://gitlab.gnome.org/GNOME/xdg-desktop-portal-gnome) | 51.0 | 2026-09-13 | 2026-12-16 | Unknown | Unknown |
| [xdg-desktop-portal-gtk](https://github.com/flatpak/xdg-desktop-portal-gtk) | 1.15.3 | 2025-03-21 | 2026-09-01 | No | 106 |
| [xdg-desktop-portal-kde](https://invent.kde.org/plasma/xdg-desktop-portal-kde) | v6.8.4 | 2026-12-01 | 2026-12-22 | Unknown | Unknown |
| [xdg-desktop-portal-wlr](https://github.com/emersion/xdg-desktop-portal-wlr) | v0.9.0 | 2026-11-12 | 2026-12-17 | No | 75 |
| [xdg-desktop-portal-hyprland](https://github.com/hyprwm/xdg-desktop-portal-hyprland) | v1.5.0 | 2026-10-28 | 2026-12-15 | No | 35 |
| [xdg-desktop-portal-xapp](https://github.com/linuxmint/xdg-desktop-portal-xapp) | master.mint27 | 2026-12-14 | 2026-12-14 | No | 7 |
| [xdg-desktop-portal-lxqt](https://github.com/lxqt/xdg-desktop-portal-lxqt) | 1.5.0 | 2026-11-04 | 2026-11-04 | No | 7 |

### Portal: identity

| Project | Host | Default branch | Languages | License (API-detected) |
| --- | --- | --- | --- | --- |
| xdg-desktop-portal | github.com | main | C | Unknown |
| xdg-desktop-portal-gnome | gitlab.gnome.org | main | C 98.3%, Meson 1.3%, CSS 0.3%, Shell 0.1% | GNU Lesser General Public License v2.1 only |
| xdg-desktop-portal-gtk | github.com | main | C | LGPL-2.1 |
| xdg-desktop-portal-kde | invent.kde.org | master | C++ 80.4%, QML 15.6%, CMake 3.2%, Python 0.5% | Other |
| xdg-desktop-portal-wlr | github.com | master | C | MIT |
| xdg-desktop-portal-hyprland | github.com | main | C++ | BSD-3-Clause |
| xdg-desktop-portal-xapp | github.com | master | C | LGPL-2.1 |
| xdg-desktop-portal-lxqt | github.com | master | C++ | LGPL-2.1 |

<!-- END GENERATED: collect-repo-metadata.py -->
