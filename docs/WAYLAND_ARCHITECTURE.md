# Wayland architecture

Under Wayland only the compositor can see the screen. A program must ask for pictures, and the compositor or the user decides. The program never tries to go around this.

There are two ways to ask, and both are implemented:

| | Portal | Native protocols |
|---|---|---|
| Source | `src/capture/portal`, `src/capture/pipewire` | `src/capture/wayland` |
| Compositors | GNOME, KDE Plasma, wlroots, and others with a portal | Those that expose the protocol, such as Sway and other wlroots compositors |
| Consent | A dialog of the desktop | Decided by the compositor; usually no dialog |
| Who chooses the source | The user | The program |
| Transport | PipeWire | `wl_shm` buffers |

## Native protocols

`WaylandConnection` binds the globals of the compositor. `createWaylandCaptureBackend()` prefers `ext-image-copy-capture-v1`, the standardized protocol, and falls back to `wlr-screencopy-unstable-v1`, its deprecated predecessor. If neither exists, the backend is unavailable and says so. The XML files are in `protocols/`; `wayland-scanner` generates the C code at build time.

```mermaid
flowchart LR
  T[CaptureTarget] --> D[DesktopGrabber]
  T --> L[ToplevelGrabber]
  D -->|one per output that intersects the area| S[ISourceCapture]
  L --> S
  S --> E[ext-image-copy-capture]
  S --> W[wlr-screencopy]
  D --> B[blit: orientation, scale, position]
  B --> P[One upright picture]
```

`DesktopGrabber` joins several monitors into one picture. It applies the rotation of each output and uses the highest scale among them, so no detail is lost.

## XWayland

An X server inside a Wayland session shows only X11 programs. The backend `xwayland` exists for that case and must be chosen explicitly.

## Limits

| Limit | Reason |
|---|---|
| No active-window capture | No protocol reveals which window is active |
| No position of windows | Clients do not know global coordinates |
| No click highlighting | Input of other programs is private |
| Global shortcuts only through the portal or the desktop settings | Key grabs do not exist |
| Buffers are copied through shared memory | DMA-BUF import is not implemented; compositors offer shared memory as a fallback |

Research on the ecosystem: [Wayland ecosystem analysis](WAYLAND_ECOSYSTEM_ANALYSIS.md).
