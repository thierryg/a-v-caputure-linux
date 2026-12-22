# Capture backends

A capture backend is the family of objects that reads the screen through one technology. There are four choices, and all of them implement the same interfaces.

```mermaid
classDiagram
  class ICaptureBackend {
    <<interface>>
    +name() string
    +capabilities() CapabilityMatrix
    +createImageCapture() IImageCapture
    +createVideoCapture() IVideoCapture
    +monitorProvider() IMonitorProvider
    +windowProvider() IWindowProvider
    +desktopBounds() Result~Rect~
  }
  class IImageCapture {
    <<interface>>
    +capture(request, stop) Result~Image~
  }
  class IVideoCapture {
    <<interface>>
    +start(request, sink, stop) Result~VideoStreamInfo~
    +stop()
  }
  class IFrameSink {
    <<interface>>
    +onFrame(frame)
    +onStreamEnded(reason)
  }
  class IFrameGrabber {
    <<interface>>
    +grab() Result~FrameView~
  }
  ICaptureBackend <|.. X11CaptureBackend
  ICaptureBackend <|.. PortalCaptureBackend
  ICaptureBackend <|.. WaylandCaptureBackend
  ICaptureBackend ..> IImageCapture
  ICaptureBackend ..> IVideoCapture
  IVideoCapture <|.. PacedVideoCapture
  IVideoCapture <|.. PortalVideoCapture
  IVideoCapture --> IFrameSink
  PacedVideoCapture --> IFrameGrabber
  IFrameGrabber <|.. X11FrameGrabber
  IFrameGrabber <|.. DesktopGrabber
  IFrameGrabber <|.. ToplevelGrabber
  PortalVideoCapture --> PipeWireVideoStream
```

## Choice

| Setting `capture.backend` | Technology | Used automatically |
|---|---|---|
| `auto` | See the next column | — |
| `x11` | XCB, MIT-SHM, Composite | First choice in an X11 session |
| `portal` | XDG Desktop Portal and PipeWire | First choice in a Wayland session, second in an X11 session |
| `wayland` | `ext-image-copy-capture-v1`, `wlr-screencopy-unstable-v1` | Second choice in a Wayland session |
| `xwayland` | X11 code inside a Wayland session | Never |

An explicit choice has no fallback, so a failure is visible instead of being hidden by another backend. XWayland is never automatic because it shows only X11 programs; the rest of the picture is black.

## Capabilities

This table repeats the rules of the `CapabilityMatrix` that each backend fills at startup.

| Feature | X11 | Portal | Native Wayland |
|---|---|---|---|
| Image: desktop, monitor, region | Yes | With the Screenshot portal | Yes |
| Image: window | With Composite | If the portal offers window sources | With `ext` protocols |
| Image: active window | With Composite | No | No |
| Video: desktop | Yes | No: a stream shows one monitor or window | Yes |
| Video: monitor, region | Yes | If the portal offers monitor sources | Yes |
| Video: window | With Composite | If the portal offers window sources | With `ext` protocols |
| Video: active window | With Composite | No | No |
| Choose whether the cursor is visible | With XFixes | If the portal offers both modes | Yes |
| Highlight mouse clicks | Yes | No | No |
| List windows | Yes | No | With `ext` protocols |
| Capture without a dialog | Yes | No | Yes, if the compositor permits it |

A `No` is a property of the display system, not a missing feature. Wayland does not tell programs which window is active, where windows are, or when the mouse is clicked. The interface disables such controls and shows the reason.

Details: [X11](X11_ARCHITECTURE.md) · [Wayland](WAYLAND_ARCHITECTURE.md) · [Portals](XDG_PORTALS.md) · [PipeWire](PIPEWIRE_ARCHITECTURE.md)
