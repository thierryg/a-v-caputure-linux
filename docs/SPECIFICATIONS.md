# Specifications

## Program

| Item | Value |
|---|---|
| Executable | `linux-capture-studio` |
| Application identifier, D-Bus name | `org.linuxcapture.Studio` |
| Language, toolkit | C++20, Qt 6.2 or later |
| License | MIT |
| Names are defined in | The first lines of `CMakeLists.txt` |

## Command line

`linux-capture-studio --help` is the reference.

| Group | Options |
|---|---|
| Capture | `--capture TARGET`, `--record TARGET`, `--action NAME` |
| Source | `--monitor`, `--window`, `--region WxH+X+Y`, `--cursor yes\|no` |
| Output | `--output`, `--overwrite`, `--format` |
| Time | `--delay`, `--duration` |
| Technology | `--backend`, `--audio-backend`, `--no-audio` |
| Information | `--list-monitors`, `--list-windows`, `--list-audio`, `--diagnostics`, `--version`, `--help` |
| Settings | `--set section.key=value`, `--log-level`, `--tray` |

Exit status: 0 success, 1 failure, 64 wrong usage. The path of the saved file is written to standard output; messages go to standard error.

## D-Bus

Name `org.linuxcapture.Studio`, object `/org/linuxcapture/Studio`, interface `org.linuxcapture.Studio`:

| Method | Argument | Result |
|---|---|---|
| `Activate` | Action: `capture-menu`, `capture-default`, `capture-desktop`, `capture-monitor`, `capture-region`, `capture-window`, `capture-active-window`, `record-toggle`, `record-pause`, `record-stop`, `show`, `settings` | `true` if the action is known |

## Files

| File | Format |
|---|---|
| `~/.config/linux-capture-studio/config.json` | JSON, schema version 1; see [Configuration](CONFIGURATION.md) |
| `~/.local/state/linux-capture-studio/history.json` | JSON: path, type, date, duration of at most 200 captures |

## Video

- Constant frame rate from 1 to 240 frames per second; time stamps come from the monotonic clock.
- Default: MP4 with H.264 (CRF 23, `veryfast`), 4:2:0, BT.709, limited range; AAC with 160 kbit/s, 48 kHz, stereo.
- If the size of a window changes during a recording, the picture is scaled to the size at the start.

Containers and codecs: [Encoding](ENCODING.md).
