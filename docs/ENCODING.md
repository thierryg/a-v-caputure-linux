# Encoding

Video and sound are encoded and stored by the FFmpeg libraries, in the process. No `ffmpeg` program is started.

```mermaid
flowchart LR
  F[Captured frame BGRx] --> SC[libswscale: size, YUV, BT.709 or BT.601]
  SC --> HW{Hardware encoder?}
  HW -->|VA-API, Vulkan| UP[Upload to a GPU surface]
  HW -->|no, or another technology| ENC
  UP --> ENC[Video encoder]
  A[Mixed samples, float] --> RS[libswresample: encoder format]
  RS --> FIFO[Frames of the size the codec needs]
  FIFO --> AE[Audio encoder]
  ENC --> MUX[Muxer, interleaved packets]
  AE --> MUX
  MUX --> PART[Temporary file]
  PART -->|finish and commit| OUT[(Final file)]
```

## Containers and codecs

`isCompatible()` in `src/domain/MediaFormats.cpp` is the reference.

| Container | Video | Audio |
|---|---|---|
| mp4 | h264, hevc, av1, vp9 | aac, opus |
| mkv | h264, hevc, av1, vp9, vp8 | aac, opus, flac, pcm |
| webm | av1, vp9, vp8 | opus |
| mov | h264, hevc | aac, pcm |

The settings page offers valid combinations only, and `Settings::sanitize()` repairs invalid ones from a file. Which encoders exist depends on the FFmpeg build: Fedora and RHEL, for example, ship OpenH264 instead of x264 and no x265.

## Quality

| Mode | Setting | Meaning |
|---|---|---|
| Constant quality | `video.quality` | CRF, CQ, or QP; lower is better; the default is 23 |
| Variable bitrate | `video.videoBitrateKbps` | Average |
| Constant bitrate | `video.videoBitrateKbps` | For streaming hardware |

Presets use the x264 names and are mapped for the other encoders. Frame sizes are rounded down to even numbers, as 4:2:0 requires. VP8 is always stored as BT.601, because its bitstream defines no other matrix.
