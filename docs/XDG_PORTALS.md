# XDG portals

The portal is a D-Bus service of the desktop, `org.freedesktop.portal.Desktop`. It shows the consent dialog and returns only what the user approved.

| Interface | Used for |
|---|---|
| `ScreenCast` | Video, and images of a window (one frame of a stream) |
| `Screenshot` | Images of the desktop, a monitor, or a region |
| `GlobalShortcuts` | Shortcuts while the program runs, where the desktop supports it |

## Session

```mermaid
sequenceDiagram
  participant S as ScreenCastSession
  participant P as Portal
  participant U as User
  participant W as PipeWire
  S->>P: CreateSession
  P-->>S: Response: session handle
  S->>P: SelectSources(types, cursor mode)
  P-->>S: Response
  S->>P: Start
  P->>U: consent and source dialog
  alt approved
    U-->>P: monitor or window
    P-->>S: Response 0: PipeWire node, position, size
    S->>P: OpenPipeWireRemote
    P-->>S: file descriptor limited to this session
    S->>W: connect with the descriptor
  else declined
    P-->>S: Response 1 → PermissionDenied or Cancelled
  end
  opt the user ends sharing in the desktop
    P-->>S: Closed → the recording is finalized
  end
  S->>P: Session.Close
```

`PortalClient` implements the request and response handshake. It subscribes to the `Response` signal before it calls the method, so a fast answer cannot be lost. Dialogs may stay open for ten minutes; other calls time out after 25 seconds. `std::stop_token` aborts a wait at any time.

`ScreenCastSessionPtr` closes the session as soon as the capture ends, so the sharing indicator of the desktop disappears immediately. No permission token is stored: every recording asks again.

## Regions

The portal has no region source. The user approves a monitor, and `CroppingSink` cuts the region out of each frame before it is encoded. For images, the `Screenshot` portal delivers the desktop and the overlay selects the region.

## Desktop differences

The program asks for the interface version, the offered source types, and the cursor modes, and derives its capabilities from the answers. It contains no list of desktops. If ScreenCast is missing, as in the portal backend shared by Cinnamon, MATE, and Xfce at the time of the [research](ECOSYSTEM_ANALYSIS.md), video on Wayland falls to the native protocols or is reported as unavailable.
