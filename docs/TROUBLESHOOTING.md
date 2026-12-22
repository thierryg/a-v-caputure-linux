# Troubleshooting

Start with `linux-capture-studio --diagnostics`. It shows the session, the backends, and every encoder with the reason why it was accepted or rejected.

| Problem | Cause and solution |
|---|---|
| "No capture backend is usable" | On Wayland, install `xdg-desktop-portal` and the backend of your desktop, for example `xdg-desktop-portal-gnome`, `-kde`, or `-wlr`. Log in again |
| No dialog appears on Wayland | `systemctl --user restart xdg-desktop-portal`; check `journalctl --user -u xdg-desktop-portal` |
| Black picture | The `xwayland` backend shows X11 programs only. Set `capture.backend` to `auto` |
| Black first second of a video | wlroots compositors send no picture until something changes on the screen |
| Active window is disabled | Wayland does not reveal it; use Window |
| "The window is minimized" | A minimized window has no content; restore it |
| No system sound | `linux-capture-studio --list-audio`. With ALSA alone, load `snd-aloop` or install a sound server |
| The microphone records the system sound | The computer has no microphone, so the sound server uses the monitor of an output as the default input. Connect a microphone, or choose a source by name |
| Wrong sound system | Set `capture.audioServer`, for example `--audio-backend pipewire` |
| No session manager for PipeWire | Install and start WirePlumber |
| H.264 or HEVC is missing | The FFmpeg of Fedora and RHEL has no x264 or x265, and RHEL 10 has no usable H.264 encoder at all. Choose WebM with VP9 or AV1, or install a complete FFmpeg, for example from RPM Fusion |
| Hardware encoder is rejected | Read the reason in the diagnostics; often a VA driver is missing, or the user is not in the group `render` |
| Print opens another program | See the conflicts with `shortcuts.py status` |
| The Print key opens the settings of GNOME | The keyboard sends F13 (XF86Tools) instead of Print. Run `make install` again, choose 2 for the shortcuts, and accept the question about the F13 code |
| No tray icon in GNOME | Install the AppIndicator extension |
| A folder cannot be used with AppArmor | Add it to `/etc/apparmor.d/local/linux-capture-studio` and reload the profile |
| `/var/log/linux-capture-studio` is empty | rsyslog or syslog-ng must run; with journald only, use `journalctl -t linux-capture-studio` |
| Flatpak: "the sandbox does not share" | The Flatpak package may write to Pictures and Videos only. Allow another folder with `flatpak override --user --filesystem=FOLDER org.linuxcapture.Studio` |
| Snap: "the snap has a private /tmp" | Use a visible folder of the home directory. For an external disk, run `sudo snap connect linux-capture-studio:removable-media` |
| Snap: "the audio device refused the stream: Access denied" | Permit sound recording, which includes the system sound: `sudo snap connect linux-capture-studio:audio-record`. Without it, record with `--no-audio` |
| ThreadSanitizer: "unexpected memory mapping" | Old GCC with a recent kernel; `make test-tsan` disables address randomization for the test |

Get more details with `--log-level DEBUG`.
