# X11 architecture

Source: `src/capture/x11`. The backend uses XCB directly.

| Extension | Purpose | If it is missing |
|---|---|---|
| MIT-SHM | Pixels through shared memory | `GetImage` over the socket (slower) |
| RandR | Monitors and their names | One monitor with the size of the screen |
| Composite | Complete content of covered windows | Window capture is disabled |
| XFixes | Cursor image | The cursor option is disabled |

## Capture sequence

```mermaid
sequenceDiagram
  participant P as PacedVideoCapture thread
  participant G as X11FrameGrabber
  participant X as X server
  participant S as IFrameSink
  P->>G: create(display, target, options)
  G->>X: connect, query extensions
  opt window target
    G->>X: find the top-level window, RedirectWindow
  end
  loop at the target frame rate
    P->>G: grab()
    opt window target
      G->>X: geometry, and a new pixmap after a resize
    end
    G->>X: ShmGetImage(area)
    X-->>G: pixels in the shared segment
    opt cursor or click highlight
      G->>X: GetCursorImage, QueryPointer
      G->>G: blend into the frame
    end
    G-->>P: FrameView, no copy
    P->>S: onFrame
  end
```

## Windows

- Windows are enumerated with `_NET_CLIENT_LIST_STACKING`, topmost first. The active window comes from `_NET_ACTIVE_WINDOW`.
- `locateWindow()` finds the top-level window that the window manager created around the client. Without decorations, only the client area is read. Client-side shadows (`_GTK_FRAME_EXTENTS`) are cut off.
- A minimized window has no content. A screenshot reports `SourceHidden`; a running recording repeats the last picture until the window returns.
- If the window closes, `onStreamEnded()` ends the recording and the file is finalized.

## Region selection

The overlay shows a frozen picture of the desktop, so that the selected pixels are exactly the ones that are saved. The selection can be moved, resized, and entered with the keyboard; see the [user guide](USER_GUIDE.md).

## Threads

Each grabber owns an XCB connection and stays on one thread. `X11Desktop`, which enumerates monitors and windows, has its own connection with a mutex. Libraries never share a connection with Qt.
