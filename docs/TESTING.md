# Testing

| Command | Content |
|---|---|
| `make test` | Everything |
| `make test-unit` | GoogleTest unit tests |
| `make test-integration` | Real display and sound servers in private sessions; media files checked with ffprobe |
| `make test-gui` | Widgets with Qt Test |
| `make test-installation` | Installer, uninstaller, and shortcuts in temporary home directories |
| `make test-performance` | Measurements with generous limits |
| `make test-asan` | All tests with AddressSanitizer, LeakSanitizer, and UBSan |
| `make test-tsan` | Unit tests with ThreadSanitizer |
| `make coverage` | HTML report in `build/coverage/report` |
| `make lint` | clang-tidy, cppcheck, shellcheck |
| `scripts/test-distributions.sh IMAGE...` | Dependencies, build, and tests in containers |

## Private sessions

Integration tests never touch the desktop, the sound cards, or the settings of the developer. `tests/support/private-session.sh` starts an own D-Bus, X server (Xvfb), or Wayland compositor (Sway without hardware), and an own sound server. `audio-session.sh` does the same for PulseAudio, PipeWire with WirePlumber, JACK, and ALSA.

| Test | Real part | Checks |
|---|---|---|
| `X11Capture` | Xvfb, Openbox | Pixel colors, covered windows, cursor, resize, key grabs |
| `WaylandCapture` | Sway | Pixel colors through the native protocols |
| `PortalAndPipeWire` | xdg-desktop-portal, PipeWire | A real screenshot and stream |
| `PortalMock_*` | A mock portal | Approval, refusal, silence, shortcuts |
| `Audio_*` | Each sound system with a 440 Hz tone | Frequency, level, duration, missing devices |
| `Codecs/*` | FFmpeg | Every valid container and codec combination |

If a server is not installed, the test ends with exit code 77, and CTest reports it as *Skipped*, never as passed.

## Continuous integration

All tests run without a display, a sound card, or root. A pipeline needs `make DEPS_FLAGS=--yes test`.

## Rules

- A new function comes with a unit test; a corrected defect comes with a test that failed before.
- Use the fakes in `tests/support/TestSupport.h` rather than sleeping.
- Suppressions in `lsan.supp` and `tsan.supp` name foreign libraries only.
