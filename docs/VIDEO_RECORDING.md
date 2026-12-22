# Video recording

## Time

`RecordingClock` is the single time base. It excludes pauses. Frame `n` is due at `n / fps`; the encode loop waits for that moment, takes the newest picture, and writes it with its index. If no new picture arrived, the previous one is repeated. If encoding is too slow, indices are skipped and shown as dropped frames. The duration of the file is therefore always right, even on a slow computer.

Sound follows the same clock: `AudioMixer::mix()` is asked for exactly the number of samples that belong to the elapsed time.

## Control

| Action | Window | Shortcut | Command line |
|---|---|---|---|
| Start or stop | Record button | `Super+Shift+R` | `--action record-toggle` |
| Pause or resume | Pause button | — | `--action record-pause` |
| Stop | Stop button, indicator, tray | — | `--action record-stop`, Ctrl+C |
| Stop automatically | Settings | — | `--duration SECONDS` |

An indicator with time and Stop button stays visible during a recording. Recording cannot start in the background without it.

## Status

The page shows duration, measured frame rate, file size, dropped frames, the audio level, lost sources, and the encoder in use.

## End of a recording

| Cause | Result |
|---|---|
| Stop, time limit, size limit | Complete file |
| Source closed, sharing ended | Complete file, with a message |
| Free space below `performance.minimumFreeMegabytes` | Complete file, with a message |
| Audio device unplugged | Recording continues with silence, with a message |
| Encoder failure | The frames until the failure are finalized if possible |
| SIGINT, SIGTERM, end of session | The file is finalized before the program exits |
| SIGKILL, power failure | A hidden temporary file `.lcs-XXXXXX` remains; MKV is then the most robust container |

See [Encoding](ENCODING.md) and [Audio capture](AUDIO_CAPTURE.md).
