# Hardware acceleration

Encoding a video on the graphics processor (GPU) leaves the main processor free. The program finds the GPUs by itself, tests them, and uses software encoding when no GPU works. Screenshots do not need a GPU.

## Technologies

| Setting | Technology | Hardware | FFmpeg encoders | Requirements |
|---|---|---|---|---|
| `vaapi` | VA-API | Intel, AMD, NVIDIA with nouveau, some ARM GPUs | `h264`, `hevc`, `av1`, `vp9`, `vp8` | A VA driver and access to `/dev/dri/renderD*` |
| `nvenc` | NVENC | NVIDIA | `h264`, `hevc`, `av1` | The NVIDIA driver |
| `qsv` | Quick Sync | Intel | `h264`, `hevc`, `av1`, `vp9` | oneVPL or Media SDK |
| `amf` | AMF | AMD | `h264`, `hevc`, `av1` | An FFmpeg with AMF and the AMF runtime |
| `vulkan` | Vulkan Video | Any GPU whose driver can encode | `h264`, `hevc`, `av1` | FFmpeg 7.1 or later |
| `v4l2` | V4L2 M2M | Codecs of ARM boards, such as Raspberry Pi 4 | `h264`, `hevc`, `vp8` | Access to `/dev/video*` |
| `rkmpp` | Rockchip MPP | RK35xx and others | `h264`, `hevc` | An FFmpeg with MPP support |
| `nvmpi` | Jetson Multimedia | NVIDIA Jetson | `h264`, `hevc` | An FFmpeg with nvmpi support |
| `omx` | OpenMAX | Old Raspberry Pi systems | `h264` | An FFmpeg with OpenMAX support |

The program needs no special build: it asks the installed FFmpeg for each encoder by name. An encoder that FFmpeg lacks is reported as such.

## Detection at startup

`detectGraphics()` runs at each start of the window or the tray icon. It reads `/sys` and opens no device, so it takes no measurable time. Then `detectHardware()` tests the encoders on a separate thread; the window can be used meanwhile. The result appears on the page **Video recording** and in the log.

Nothing is cached between two starts. The hardware is examined again when a recording begins, so an external GPU or a driver update is noticed.

```mermaid
sequenceDiagram
  participant A as Application
  participant C as AppController
  participant T as Detection thread
  participant P as Video page
  A->>C: detectHardware()
  C->>T: start
  A->>P: show the window
  T->>T: read /sys, test the encoders
  T-->>C: HardwareReport (queued)
  C-->>P: hardwareDetected()
```

## Selection for a recording

An encoder in FFmpeg does not prove that the hardware works. `EncoderSelector` skips a technology whose hardware is absent. It then encodes test frames with the real settings and size, and accepts a candidate only if video comes out.

```mermaid
flowchart TD
  start[Codec and settings] --> next{Next candidate?}
  next -->|none left| fail[EncoderInitFailed with all reasons]
  next -->|hardware| allowed{Permitted by video.hardware?}
  next -->|software| probe
  allowed -->|no| reject[Record the reason]
  allowed -->|yes| chroma{4:2:0?}
  chroma -->|no| reject
  chroma -->|yes| present{Hardware present and accessible?}
  present -->|no| reject
  present -->|yes| probe{Test encode returns video?}
  probe -->|no| reject
  probe -->|yes| ok[Use it]
  reject --> next
```

The order is that of the table, then software (`libx264`, `libopenh264`, `libx265`, `libsvtav1`, `libaom-av1`, `libvpx`). If the setting names one technology that fails, software encoding is used and the status shows why.

## Several GPUs

**Settings › Video › Graphics processor** (`video.gpu`) selects one GPU. With *Automatic*, the GPU that drives the display comes first. If the chosen GPU is not there, the choice is ignored.

## Check your computer

The button **Test the encoders** on the Diagnostics page, or this command, lists the GPUs and every candidate with its result:

```sh
linux-capture-studio --diagnostics
```

| Message | Meaning |
|---|---|
| `no permission to use /dev/dri/renderD128` | Add the user to the group `render`: `sudo usermod -aG render "$USER"`, then log in again |
| `FFmpeg was built without the … encoder` | Install an FFmpeg with this encoder, for example from RPM Fusion or Packman |
| `the encoder returned no video` | The driver accepts frames but does not work; update it |

V4L2 codecs are used only if the kernel names the device as a codec. FFmpeg opens the `/dev/video*` devices to find it, and a camera must not be opened for that.

The AppArmor profile permits `/dev/dri`, `/dev/nvidia*`, and the Rockchip and Jetson engines, but not `/dev/video*`, because cameras have the same names. On a board with a V4L2 codec, add a rule for its device to `/etc/apparmor.d/local/linux-capture-studio`.

At the same bitrate, software encoders usually give better quality. The technologies that were really tested are listed in [Project status](../PROJECT_STATUS.md).
