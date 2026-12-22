# Performance Comparison

> **Theoretical analysis.** No benchmark was run for this document. Numbers are either arithmetic or quotes from project documentation. Do not use them as measured results.

Research date: 2026-12-22.

## 1. Data volume

Uncompressed BGRA frames use 4 bytes per pixel:

| Resolution | Bytes per frame | 30 fps | 60 fps |
| --- | --- | --- | --- |
| 1920 x 1080 | 8,294,400 | 249 MB/s | 498 MB/s |
| 2560 x 1440 | 14,745,600 | 442 MB/s | 885 MB/s |
| 3840 x 2160 | 33,177,600 | 995 MB/s | 1,991 MB/s |

Each CPU copy costs at least one read and one write of this volume. NV12 needs 1.5 bytes per pixel, so conversion before queueing lowers memory traffic by 62.5 percent.

A queue of 30 BGRA frames at 3840 x 2160 holds about 995 MB. **Queue limits must therefore count bytes, not only frames.**

## 2. Cost by capture path

| Path | Copies seen by the CPU | Main cost | Basis |
| --- | --- | --- | --- |
| X11 GetImage | Server copy, socket transfer, client copy | Bandwidth | [1] |
| X11 MIT-SHM | Server copy into shared memory | One copy per frame | [1] |
| X11 with XDamage | As above, only for changed frames | Depends on content | [2] |
| PipeWire, shared memory | Compositor download and client read | GPU readback | [3] |
| PipeWire, DMA-BUF, software encoder | Import, then download before encoding | GPU readback | [3] |
| PipeWire, DMA-BUF, hardware encoder | None in the ideal case | GPU time | [4] |
| Screenshot portal | File written and read again | Latency, not throughput | [5] |

The copy counts are **analysis** based on the documents cited. Drivers and compositors can behave differently.

```mermaid
flowchart LR
    subgraph A[Memory path]
        A1[GPU frame] --> A2[Copy to memory] --> A3[Convert] --> A4[CPU encoder]
    end
    subgraph B[Zero-copy path]
        B1[GPU frame] --> B2[DMA-BUF import] --> B3[GPU encoder]
    end
```

## 3. Published figures

Two projects publish numbers. Both describe their own product, and neither was reproduced here.

**wl-screenrec** calls its test "relatively unscientific". Setup: 3840 x 2160 at 60 Hz on an i9-11900H [4].

| Command | CPU use | GPU 3D | GPU video |
| --- | --- | --- | --- |
| `wf-recorder` | about 500% | +44% | 0% |
| `wf-recorder` with `h264_vaapi` | about 75% | +88% | +23% |
| `wl-screenrec` | about 2.5% | +91% | +30% |

**GPU Screen Recorder** states a cost between less than 1% and 2% of the game frame rate at 4K and 60 fps [6]. The method is not described on that page.

**Analysis:** the direction is plausible, because the removed copies match the volumes in section 1. The exact values apply only to the authors' machines and versions.

## 4. Expected bottlenecks

| Component | Risk | Mitigation |
| --- | --- | --- |
| Capture thread | Blocked by a slow encoder | Bounded queue; drop or repeat frames |
| Color conversion | High CPU use at 4K | Use the scaler of the media library; later the GPU |
| Software encoding | Too slow at 4K60 | Fast preset, hardware encoder, or lower frame rate |
| Cursor blending | Small | Cache the image by serial number |
| Muxing | Blocked by slow storage | Separate thread |
| GUI | Preview copies | Low preview rate |

OBS Studio repeats the last frame when its queue is full [7]. SimpleScreenRecorder limits its buffer to 30 frames [8].

## 5. Application comparison

| Application | Path in the inspected source | Theoretical class |
| --- | --- | --- |
| wl-screenrec | DMA-BUF to VA-API | GPU only |
| GPU Screen Recorder | GPU capture to hardware encoder | GPU only |
| OBS Studio | DMA-BUF into a GPU compositor, then encoder | GPU composition |
| GNOME Shell | DMA-BUF pipelines with fallback | GPU first |
| wf-recorder | DMA-BUF or shared memory | Mixed |
| Kooha | PipeWire, CPU conversion in the default profiles | CPU |
| SimpleScreenRecorder | MIT-SHM and software scaling | CPU |

Sources: [4][6][9][10][11][12][13]. The class says nothing about quality or stability.

## 6. Reproducible benchmark protocol

### 6.1 Environment record

Record these values with every result: CPU, GPU, driver, kernel, distribution, compositor and version, session type, PipeWire and FFmpeg versions, monitor resolution and refresh rate, power profile, storage type, and commit identifier.

### 6.2 Scenarios

| ID | Content | Duration |
| --- | --- | --- |
| S1 | Static desktop | 60 s |
| S2 | Scrolling text at constant speed | 60 s |
| S3 | Full-screen video at 60 fps | 60 s |
| S4 | GPU load from a test program such as `vkcube` | 60 s |
| S5 | S3 with microphone and system audio | 30 min, for drift |

### 6.3 Variables

- Resolution: 1920 x 1080 and 3840 x 2160.
- Frame rate: 30 and 60 fps.
- Backend: XCB with SHM, XCB without SHM, and portal with PipeWire.
- Encoder: one software and one hardware encoder.

### 6.4 Metrics

| Metric | Tool | Target for review |
| --- | --- | --- |
| CPU time | `pidstat -p PID 1` or cgroup statistics | Compare with the baseline |
| Peak memory | `VmHWM` in `/proc/PID/status` | Stable over time |
| Frames written | `ffprobe -count_frames` | Expected count minus 1% |
| Dropped or repeated frames | Application counters | Reported, never hidden |
| A/V offset | Flash and beep clip, measured at start and end | Less than 40 ms change |
| Screenshot latency | Timestamps in the log | Median and 95th percentile |

The target values are proposals for this project. They do not come from a standard.

### 6.5 Procedure

1. Reboot, wait two minutes, and close other applications.
2. Measure the idle baseline for 60 seconds.
3. Run each configuration five times in random order.
4. Discard no run without a written reason.
5. Report the median, minimum, and maximum.
6. Keep raw data, scripts, and output files.
7. Compare applications only with the same codec, preset, bitrate, resolution, and frame rate.

### 6.6 Report rules

- Label results as measured, with the environment record.
- Do not compare results from different machines.
- State when encoder settings could not be matched.

## References

- [1] MIT-SHM: The MIT Shared Memory Extension. <https://www.x.org/releases/current/doc/xextproto/shm.html>
- [2] X Damage extension protocol. <https://gitlab.freedesktop.org/xorg/proto/xorgproto/-/blob/master/damageproto.txt>
- [3] PipeWire: DMA-BUF Sharing (documentation source). <https://gitlab.freedesktop.org/pipewire/pipewire/-/blob/master/doc/dox/internals/dma-buf.dox>
- [4] wl-screenrec README. <https://github.com/rosalyntg/wl-screenrec/blob/HEAD/README.md>
- [5] XDG Desktop Portal: Screenshot. <https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.Screenshot.html>
- [6] GPU Screen Recorder README. <https://git.dec05eba.com/gpu-screen-recorder/about/>
- [7] OBS Studio backend design. <https://docs.obsproject.com/backend-design>
- [8] SimpleScreenRecorder, Synchronizer.cpp. <https://github.com/MaartenBaert/ssr/blob/HEAD/src/AV/Output/Synchronizer.cpp>
- [9] OBS Studio, linux-pipewire/pipewire.c. <https://github.com/obsproject/obs-studio/blob/HEAD/plugins/linux-pipewire/pipewire.c>
- [10] GNOME Shell, screencastService.js. <https://gitlab.gnome.org/GNOME/gnome-shell/-/blob/main/js/dbusServices/screencast/screencastService.js>
- [11] wf-recorder, src/main.cpp. <https://github.com/ammen99/wf-recorder/blob/HEAD/src/main.cpp>
- [12] Kooha, profiles.yml. <https://github.com/SeaDve/Kooha/blob/HEAD/data/resources/profiles.yml>
- [13] SimpleScreenRecorder, X11Input.cpp. <https://github.com/MaartenBaert/ssr/blob/HEAD/src/AV/Input/X11Input.cpp>
