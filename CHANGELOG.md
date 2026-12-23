# Changelog

The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and versions follow [Semantic Versioning](https://semver.org/).

## [Unreleased]

### Added

- Gallery: shows the captured images and plays the captured videos with sound.
- Information about the selected image or video: resolution, colors, frames, frame rate, codecs, and more.
- **Open with** lists the applications for the type of the file, such as GIMP or VLC; **Show in the folder** selects the file in the file manager of the desktop.
- History: images and videos in separate tabs, with a preview and the information about the selected file.
- **Open in GIMP** for images.
- **Copy the image** on the capture page and in the gallery.
- The About page shows the license, MIT, with its complete text.

### Changed

- Captures are copied to the clipboard by default. Settings saved by version 1.0.0 are switched on once; the option can be turned off again.

## [1.0.0] – 2026-12-22

### Added

- Screenshots of the desktop, a monitor, a region, a window, or the active window as PNG, JPEG, WebP, BMP, TIFF, or AVIF.
- Video recording with sound as MP4, MKV, WebM, or MOV; pause, limits, countdown, and an indicator.
- Capture panel on the Print key: image or video, target, and sound sources.
- Capture backends: X11, XDG Desktop Portal with PipeWire, native Wayland protocols, and XWayland.
- Audio backends: PulseAudio, PipeWire, JACK, and ALSA, with automatic selection.
- Detection of the GPUs at each start; encoding with VA-API, NVENC, Quick Sync, AMF, Vulkan Video, V4L2, Rockchip MPP, Jetson, or OpenMAX, with an explained fallback to software.
- About dialog with the project page and the license.
- Interface in English, French, Spanish, German, Dutch, Portuguese, and Italian.
- Installer and uninstaller, shortcuts for eight desktops, optional tray icon.
- Optional log file in `/var/log` with logrotate, and an AppArmor profile.
- Packages: DEB, RPM, Arch, Gentoo, Flatpak, Snap.
