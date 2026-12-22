# Performance

## Measurements

`make test-performance` prints these figures. They come from one run on an x86-64 computer with 16 logical processors, in a Release build, while other jobs were running. They show orders of magnitude and are not a benchmark.

| Operation, 1920 × 1080 | Result |
|---|---|
| Frame hand-off between threads | 0.6 ms |
| BGRx to RGBA | 3.6 ms |
| PNG, compression 6 | 62 ms |
| JPEG, quality 92 | 22 ms |
| WebP, quality 90 | 185 ms |
| AVIF, speed 8 | 271 ms |
| Mixing four sound sources | More than 6000 times real time |
| Software H.264, `veryfast` | 84 frames/s, 29 ms of CPU time per frame |

At 30 frames per second, software H.264 therefore needs slightly less than one processor core. A hardware encoder takes most of this work away; it was not measured, because the test runs in software mode.

## Design choices

- X11 frames are read into shared memory and passed on without a copy.
- `FrameMailbox` copies each frame once, into one of three reused buffers. The capture thread never waits for the encoder.
- A slow encoder drops frames instead of filling the memory.
- Unchanged native Wayland frames are reported as unchanged and not copied.
- Only one image is kept for a screenshot; it is encoded in memory and written once.

## Tuning

| Symptom | Setting |
|---|---|
| Dropped frames | Hardware encoder, a faster `video.preset`, lower frame rate or size |
| Large files | Higher `video.quality` value, HEVC or AV1 |
| Crackling sound | Higher `performance.audioBufferMs` |
