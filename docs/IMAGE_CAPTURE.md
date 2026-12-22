# Image capture

A screenshot is exactly one frame. No audio device is opened and no video encoder is started. The sequence is in [Sequence diagrams](SEQUENCE_DIAGRAMS.md).

## Targets

| Target | `--capture` value | Notes |
|---|---|---|
| All monitors | `desktop` | One picture |
| One monitor | `monitor` | `--monitor NAME`; default: the primary one |
| Region | `region` | Overlay, or `--region 640x480+10+20` |
| Window | `window` | Click a window, or `--window ID` on X11 |
| Active window | `active-window` | X11 only |

## Formats

| Format | Library | Options |
|---|---|---|
| PNG | libpng | Compression 0–9, filter strategy |
| JPEG | libjpeg-turbo | Quality, 4:2:0, 4:2:2, or 4:4:4, progressive |
| WebP | libwebp | Quality or lossless, effort |
| BMP | Built in | — |
| TIFF | libtiff | None, LZW, Deflate |
| AVIF | libavif | Quality, speed |

JPEG and BMP have no transparency, so transparent pixels are blended with white. `image.embedMetadata` stores the program name and the time; window titles are never stored.

## Files

Default folder: `~/Pictures/Screenshots` (the XDG pictures directory). The name pattern accepts `{date}`, `{time}`, `{ms}`, `{target}`, `{app}`, and `{n}`. Path separators in a value are replaced, so a window class cannot change the folder. A generated name never overwrites a file; `(2)` is appended instead.
