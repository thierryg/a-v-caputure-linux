# Configuration

Every setting can be changed in the window. Settings are stored in `~/.config/linux-capture-studio/config.json`, or below `$XDG_CONFIG_HOME`.

```mermaid
flowchart TD
  F[(config.json)] --> L[JsonSettingsStore.load]
  L -->|no file| D[Defaults of Settings]
  L -->|not valid JSON| K[Rename to config.json.corrupt, use defaults]
  L --> S[sanitize: clamp numbers, repair combinations]
  D --> S
  K --> S
  S --> O[OverlaySettingsStore: command line options, never saved]
  O --> A[AppController]
  U[Settings page or --set] --> W[JsonSettingsStore.save: atomic]
  W --> F
```

- Unknown keys, written by a newer version, are kept.
- An upgrade never overwrites the file.
- Command line options such as `--backend` apply to one run only.

## Change a setting from a script

```sh
linux-capture-studio --set general.language=fr --set video.container=mkv
```

## Settings

| Key | Meaning | Default |
|---|---|---|
| `general.language` | Interface language: `en`, `fr`, `es`, `de`, `nl`, `pt`, `it`; empty follows the system | empty |
| `general.theme` | `system`, `light`, `dark` | `system` |
| `general.defaultMode` | Page shown at start: `image`, `video` | `image` |
| `general.filenamePattern` | File names; see [Image capture](IMAGE_CAPTURE.md) | `Capture_{date}_{time}` |
| `general.confirmOverwrite` | Ask before a chosen file is replaced | `true` |
| `general.notifications` | Desktop notifications | `true` |
| `general.trayEnabled` | Icon in the system tray | `false` |
| `image.directory` | Folder for images; empty = pictures directory + `/Screenshots` | empty |
| `image.format` | `png`, `jpeg`, `webp`, `bmp`, `tiff`, `avif` | `png` |
| `image.pngCompression` | 0 (none) – 9 (best) | `6` |
| `image.pngStrategy` | `default`, `filtered`, `huffman`, `rle` | `default` |
| `image.jpegQuality` | 1 – 100 | `92` |
| `image.jpegSubsampling` | `yuv420`, `yuv422`, `yuv444` | `yuv444` |
| `image.jpegProgressive` | Progressive JPEG | `false` |
| `image.webpQuality` | 0 – 100 | `90` |
| `image.webpLossless` | Lossless WebP | `false` |
| `image.webpEffort` | 0 (fast) – 6 (small) | `4` |
| `image.tiffCompression` | `none`, `lzw`, `deflate` | `lzw` |
| `image.avifQuality` | 0 – 100 | `80` |
| `image.avifSpeed` | 0 (slow) – 10 (fast) | `8` |
| `image.embedMetadata` | Store program name and time | `true` |
| `image.copyToClipboard` | Also copy the image. A file without `schemaVersion` 2 is switched to `true` once | `true` |
| `image.postAction` | `none`, `open-file`, `open-folder` | `none` |
| `video.directory` | Folder for videos; empty = videos directory + `/Captures` | empty |
| `video.container` | `mp4`, `mkv`, `webm`, `mov` | `mp4` |
| `video.videoCodec` | `h264`, `hevc`, `av1`, `vp9`, `vp8` | `h264` |
| `video.audioCodec` | `aac`, `opus`, `flac`, `pcm` | `aac` |
| `video.hardware` | `auto`, `software`, `vaapi`, `nvenc`, `qsv`, `amf`, `vulkan`, `v4l2`, `rkmpp`, `nvmpi`, `omx`; see [Hardware acceleration](HARDWARE_ACCELERATION.md) | `auto` |
| `video.gpu` | Identifier from `--diagnostics`, for example `0000:02:00.0`; empty = automatic. An absent GPU is ignored | empty |
| `video.width` | Output width; 0 = source | `0` |
| `video.height` | Output height; 0 = source | `0` |
| `video.framesPerSecond` | 1 – 240 | `30` |
| `video.rateControl` | `quality`, `vbr`, `cbr` | `quality` |
| `video.quality` | 0 – 63, lower is better | `23` |
| `video.videoBitrateKbps` | 100 – 500000 | `8000` |
| `video.preset` | x264 preset name | `veryfast` |
| `video.profile` | Codec profile; empty = chosen by the encoder | empty |
| `video.pixelFormat` | `yuv420`, `yuv422`, `yuv444` | `yuv420` |
| `video.colorSpace` | `bt709`, `bt601` | `bt709` |
| `video.colorRange` | `limited`, `full` | `limited` |
| `video.gopSize` | Keyframe distance in frames; 0 = two seconds | `0` |
| `video.threads` | Encoder threads; 0 = automatic | `0` |
| `video.audioBitrateKbps` | 16 – 1024 | `160` |
| `video.audioSampleRate` | 8000 – 192000 Hz | `48000` |
| `video.audioChannels` | 1 or 2 | `2` |
| `video.fastStart` | Put the MP4 or MOV index first | `true` |
| `video.recordMicrophone` | Record a microphone | `false` |
| `video.microphone` | Identifier from `--list-audio` | `default` |
| `video.recordSystemAudio` | Record the system output | `true` |
| `video.systemAudio` | Identifier from `--list-audio` | `default` |
| `video.microphoneGainPercent` | 0 – 400 | `100` |
| `video.systemGainPercent` | 0 – 400 | `100` |
| `video.audioOffsetMs` | -2000 – 2000; positive delays the sound | `0` |
| `video.stopAfterSeconds` | Time limit; 0 = none | `0` |
| `video.stopAfterMegabytes` | Size limit; 0 = none | `0` |
| `capture.backend` | `auto`, `x11`, `portal`, `wayland`, `xwayland`; read at startup | `auto` |
| `capture.audioServer` | `auto`, `pulseaudio`, `pipewire`, `jack`, `alsa`; read at startup | `auto` |
| `capture.target` | Target of the default shortcut | `desktop` |
| `capture.monitor` | Monitor name; empty = primary | empty |
| `capture.cursorInImages` | Show the cursor in images | `false` |
| `capture.cursorInVideos` | Show the cursor in videos | `true` |
| `capture.highlightClicks` | Ring around mouse clicks (X11) | `false` |
| `capture.windowDecorations` | Include the title bar (X11) | `true` |
| `capture.hideMainWindow` | Hide this program during a capture | `true` |
| `capture.delaySeconds` | Delay before an image, 0 – 60 | `0` |
| `capture.countdownSeconds` | Countdown before a video, 0 – 60 | `3` |
| `performance.audioBufferMs` | 40 – 1000 | `120` |
| `performance.minimumFreeMegabytes` | Recording stops below this free space | `256` |
| `diagnostics.logLevel` | `ERROR`, `WARNING`, `INFO`, `DEBUG`, `TRACE` | `INFO` |
| `diagnostics.logToFile` | Personal log in `~/.local/state/linux-capture-studio` | `false` |
| `diagnostics.logToSyslog` | Send log messages to journald or syslog | `true` |
| `shortcuts.enabled` | Shortcuts registered by the running program | `false` |

## Shortcuts

Keys below `shortcuts` hold a key sequence for each action:

| Key | Default |
|---|---|
| `shortcuts.capture-menu` | `Print` |
| `shortcuts.capture-default` | empty |
| `shortcuts.capture-region` | `Shift+Print` |
| `shortcuts.capture-window` | `Ctrl+Print` |
| `shortcuts.capture-active-window` | `Alt+Print` |
| `shortcuts.record-toggle` | `Meta+Shift+R` |

They apply while the program runs and `shortcuts.enabled` is true. Permanent shortcuts belong to the desktop; see [Desktop integration](DESKTOP_INTEGRATION.md).

## Logging

| Destination | Setting | Location |
|---|---|---|
| Standard error | Always | Terminal |
| System log | `diagnostics.logToSyslog` | `journalctl -t linux-capture-studio` |
| `/var/log` | The same, plus the installer option `--system-log` | `/var/log/linux-capture-studio/application.log` |
| Personal file | `diagnostics.logToFile` | `~/.local/state/linux-capture-studio/application.log`, one rotation at 5 MiB |

The installer option writes a rule for rsyslog or syslog-ng and a logrotate file: weekly rotation, or earlier above 10 MB, with eight compressed generations. The program itself never writes to `/var/log`, so it needs no privileges. Members of the group `adm` can read the file.
