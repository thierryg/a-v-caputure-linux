# User guide

## The Print key

![Capture panel](images/capture-panel.png)

Print opens a small window:

1. Choose **Image** or **Video**.
2. Choose what to capture: the entire screen, a region, or a window. With several monitors, choose between **All screens** and **This screen**.
3. For a video, choose the sound: an output of the system, a microphone, and one application. They can be combined; **Not recorded** leaves one out. The program remembers the output and the microphone.
4. Select **Capture** or **Start recording**. Enter and a double click on the target do the same. For a region or a window, you then point at it with the mouse.

Print followed by Enter takes the default target. Escape closes the window. While a video is recorded, Print offers to stop or pause it.

## Take a screenshot

![Image capture page](images/image-capture.png)

1. Choose what to capture: entire desktop, monitor, region, window, or active window.
2. Choose the format and, if needed, a delay.
3. Select **Capture**. The program hides its window, takes one picture, and shows it.

**Capture as…** asks for a file name first.

### Select a region

Drag with the mouse. Drag inside the frame to move it, or its handles to resize it. The arrow keys move it by one pixel. **Capture**, next to the frame, or Enter confirms; **Cancel** or Escape gives up.

## Record a video

![Video recording page](images/video-recording.png)

1. Choose what to record.
2. Choose the file format, the codec, and the frame rate.
3. Choose the sound: the system output, a microphone, one application, or a mixture.
4. Select **Start recording**. After the countdown, an indicator with the elapsed time appears.
5. Select **Pause** or **Stop**. The indicator, the tray icon, and `Super+Shift+R` can also stop.

On Wayland, your desktop asks which screen or window you want to share. This happens for each recording and cannot be turned off.

## Sources, history, settings

![Capture sources page](images/capture-source.png)

*Capture sources* lists monitors, windows, and sound sources. *History* lists recent files; clearing it does not delete the files.

![Settings page](images/settings.png)

A changed setting applies after **Apply**. See [Configuration](CONFIGURATION.md) for all of them. Images are stored in `Pictures/Screenshots` and videos in `Videos/Captures` until you choose other folders.

## Command line

```sh
linux-capture-studio --capture monitor --output shot.png
linux-capture-studio --capture region --region 640x480+10+20 --format webp
linux-capture-studio --capture active-window --delay 3
linux-capture-studio --record monitor --duration 30 --output demo.mkv
linux-capture-studio --record window --audio-backend pipewire
linux-capture-studio --action record-stop
linux-capture-studio --list-monitors
linux-capture-studio --list-audio
```

The exit status is 0 on success, 1 on failure, and 64 for a wrong option.

## Shortcuts and tray

See [Desktop integration](DESKTOP_INTEGRATION.md).

## Problems

![Diagnostics page](images/diagnostics.png)

The *Diagnostics* page shows what works on your computer. *About* shows the version and the address of the project; **Project page and license…** opens a window with the complete license. The tray menu has the same entry. See also [Troubleshooting](TROUBLESHOOTING.md).
