# Project status

Version 1.0.0, 2026-12-22. Only results that were really obtained are listed. "Not tested" means exactly that.

## Tests

| Check | Result |
|---|---|
| Complete suite, Release, Ubuntu 22.04 | 324 of 324 tests passed |
| AddressSanitizer, LeakSanitizer, UBSan | 323 of 323 tests passed (all except the performance test) |
| ThreadSanitizer (GCC 14): unit, X11, four sound systems | Passed without a data race. In GUI and media tests, the only reports come from inside Qt, GLib, and SVT-AV1, which are not instrumented |
| Coverage | 83 % of lines, 86 % of functions |
| clang-tidy, cppcheck, shellcheck | No finding |
| Performance | See [Performance](docs/PERFORMANCE.md) |

Leak suppressions name third-party libraries only: fontconfig, D-Bus, x265, and the NVIDIA driver.

## Distributions

Each row is a container that starts bare: `install-deps.sh`, build, unit tests, GUI tests, and media files checked with ffprobe.

| Distribution | Result |
|---|---|
| Debian 12, 13 | Passed |
| Ubuntu 22.04, 24.04, 25.10 | Passed |
| Fedora 43, 44 | Passed; HEVC tests skipped, because FFmpeg has no encoder |
| AlmaLinux 9 | Passed; HEVC tests skipped |
| AlmaLinux 10 | Passed; 20 of 41 media tests skipped, because FFmpeg lacks encoders |
| openSUSE Tumbleweed | Passed; HEVC tests skipped |
| openSUSE Leap 15.6 | Passed; 27 of 41 media tests skipped, because FFmpeg lacks encoders |
| Arch Linux | Passed |
| Alpine 3.21 | Passed |
| Debian 11 | **Not built.** The security repository answers 404 for required packages |
| Ubuntu 20.04 | **Not built.** The release has no Qt 6; `install-deps.sh` says so and points to the Flatpak package |
| Gentoo, Void, Mageia, RHEL | Package names are in the table of `install-deps.sh`; **not tested**. RHEL uses the packages of AlmaLinux |
| Linux Mint 22 | The DEB package of Ubuntu 24.04 passed; not built there |

## Packages

| Format | Result |
|---|---|
| DEB | Ubuntu 22.04: built, installed, used, and removed (virtual machine). Debian 13, Ubuntu 24.04, and Linux Mint 22: installed, started, and removed (containers) |
| RPM | Fedora 44, AlmaLinux 9, and openSUSE Tumbleweed: built, installed, started, and removed (containers) |
| Arch | Built, installed, started, and removed (container) |
| Flatpak | Built, installed, used, and removed (virtual machine); captures stay, and folders that the sandbox does not share are refused |
| Snap | Built with snapcraft, installed, used, and removed (virtual machine); captures stay. Sound was recorded after `snap connect linux-capture-studio:audio-record`; without this permission, a recording with sound is refused |
| Gentoo ebuild | Written; **not built** |

## Verified in a virtual machine

Installation from source with log file and AppArmor; all image formats and an H.264 recording under the enforced profile without a denial; refused access to `~/.ssh`; rotation by logrotate; repeated installation; complete removal that keeps settings and captures.

## Not tested

- A login session of GNOME, KDE Plasma, or another desktop on Wayland. The portal was tested with xdg-desktop-portal-wlr and with a mock.
- `ext-image-copy-capture-v1`: the code is complete, but the compositor of the tests offers only `wlr-screencopy`.
- XWayland as capture source, and a tray icon in a real panel.
- Registration of shortcuts in Cinnamon, MATE, and Xfce with their real settings programs.
- Real sound cards; the tests use virtual devices.
- AMF, Vulkan Video, V4L2, Rockchip MPP, Jetson, and OpenMAX encoders: the code is complete, but the hardware or an FFmpeg with the encoder was missing. Quick Sync could not be opened on the development computer. VA-API (Intel) and NVENC (NVIDIA) recorded valid files there.

## Known limits

- Frames from PipeWire use shared memory; DMA-BUF import is not implemented.
- OSS and sndio have no native backend.
- AppArmor does not protect on Fedora, RHEL, and other systems with SELinux; there is no SELinux profile.

## Ecosystem research

| Item | State |
|---|---|
| Last research | 2026-12-22; method in [Research methodology](docs/references/RESEARCH_METHODOLOGY.md) |
| Investigated | 27 applications, the portal backends, and the capture protocols: [Ecosystem analysis](docs/ECOSYSTEM_ANALYSIS.md), [Repositories](docs/references/REPOSITORIES.md) |
| Archived | Peek, Green Recorder |
| Unmaintained or superseded | gnome-screenshot, vokoscreen |
| Dormant | HotShots (2021), recordMyDesktop (2023) |
| To be watched | Shutter (maintenance mode), Ksnip (looks for maintainers), SimpleScreenRecorder (no tag since 2021) |
| Needs further investigation | GPU Screen Recorder (its server refused automated reading), and entries marked *Not verified* |
| New project | Satty, an annotation tool for wlroots |

Changes on Wayland that matter here:

- Mutter removed its X11 session in 50; Plasma 6.8 is announced as Wayland only.
- Version 3 of the Screenshot portal has explicit targets.
- `wlr-screencopy` is deprecated in favor of `ext-image-copy-capture-v1`.
- The portal backend of Cinnamon, MATE, and Xfce has no ScreenCast.
