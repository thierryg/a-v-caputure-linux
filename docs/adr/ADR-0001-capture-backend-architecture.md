# ADR-0001: Capture backend architecture

- **Status:** Accepted
- **Date:** 2026-12-22
- **Evidence:** [Ecosystem analysis](../ECOSYSTEM_ANALYSIS.md), [Architecture comparison](../ARCHITECTURE_COMPARISON.md), [Technical feasibility](../TECHNICAL_FEASIBILITY.md)

## Context

The application must take screenshots and record video with audio on X11 and on Wayland, on every major desktop. The two display technologies differ in more than their API:

| Question | X11 | Wayland |
|---|---|---|
| Who may read the screen? | Every client | Only the compositor |
| Who chooses the source? | The application | The user, in a dialog owned by the desktop |
| How do frames arrive? | The client pulls them | The compositor pushes them through PipeWire |
| Can windows be enumerated? | Yes (EWMH) | No |

The ecosystem study adds a time dimension: Mutter removed its X11 session backend in its 50 development cycle [1], and KDE announced a Wayland-only Plasma 6.8 [2]. The portal path is therefore the long-term path, while X11 remains necessary for LTS distributions and for desktops whose portal backend has no ScreenCast interface, such as the shared Cinnamon/MATE/Xfce backend [3].

## Decision

1. **Abstract Factory per display technology.** `ICaptureBackend` creates `IImageCapture` and `IVideoCapture` objects and exposes a `CapabilityMatrix`. There are three factories: `X11CaptureBackend`, `PortalCaptureBackend`, and `WaylandCaptureBackend`. The choice between them is in [ADR-0002](ADR-0002-backend-selection.md).
2. **PipeWire is a transport, not a backend.** `PipeWireVideoStream` is used *by* the portal backend. PipeWire alone cannot select or authorize a screen source.
3. **XWayland is never automatic.** An X server inside a Wayland session exposes only X11 clients. The X11 code can run there when the user asks for it.
4. **Push interface.** Every backend delivers frames to an `IFrameSink`. X11 and native Wayland convert their pull model to push with one shared paced thread.
5. **Capture and encoding never meet.** `lcs_capture` and `lcs_encoding` are separate libraries without a mutual dependency. `RecordingSession` connects them through a triple buffer.
6. **Regions are a target, not an interface.** X11 reads a sub-image on the server; the ScreenCast portal offers no region source [4], so the portal backend crops on the client.

## Rationale

### Why C++20

PipeWire, FFmpeg, XCB, PulseAudio, and the image codecs are C libraries; C++ calls them without a binding layer and wraps them in RAII types. C++20 adds `std::jthread`, `std::stop_token`, and `std::span`, all used here. C++23 would add `std::expected`, but GCC 11 on Ubuntu 22.04 LTS does not provide it; see [ADR-0005](ADR-0005-error-model.md). Rust was a credible alternative: see [Programming language comparison](../PROGRAMMING_LANGUAGE_COMPARISON.md).

### Why Qt 6

One toolkit covers widgets, D-Bus, translations, high-DPI handling, and both display protocols, under the LGPL. It is present on every targeted distribution.

### Why X11 and Wayland need different implementations

The table above shows that authorization, source selection, and data flow are all inverted. A shared implementation would be a union of special cases.

### Why XDG Desktop Portal

It is the only interface implemented across GNOME, KDE Plasma, and wlroots compositors, so it is the first choice. Compositor protocols work only on part of the ecosystem and are the second choice: `ext-image-copy-capture-v1`, then its deprecated predecessor `wlr-screencopy`. The portal also shows the consent dialog that this project must never bypass.

### Why PipeWire for continuous streams

The ScreenCast portal hands out a PipeWire connection; there is no other transport. Sound is a separate decision: see [ADR-0003](ADR-0003-audio-backends.md).

### Why FFmpeg rather than GStreamer

The recorder needs a fixed pipeline of convert, encode, and mux, with exact control over timestamps and over encoder probing. libav offers that directly. GStreamer excels at dynamic graphs, which are not needed; its plugin set is also harder to predict across distributions. See [Recommended technology stack](../RECOMMENDED_TECHNOLOGY_STACK.md).

### Why no existing application is reused

Every close functional competitor is GPL-licensed, which is incompatible with an MIT code base, and none covers screenshots and recording on both display technologies with typed capability reporting. Architecture ideas were studied; no source code was copied.

## Consequences

- Adding a backend means implementing one factory and adding one candidate to `selectBackend()`. The native Wayland backend was added this way.
- The user interface never asks "is this Wayland?"; it asks the capability matrix.
- Frames are copied once into the triple buffer. This costs memory bandwidth (about 250 MB/s for 1080p30) and buys full decoupling from encoder latency.
- DMA-BUF import is not implemented; compositors fall back to shared memory. See [PipeWire architecture](../PIPEWIRE_ARCHITECTURE.md).

## Alternatives considered

| Alternative | Reason for rejection |
|---|---|
| GStreamer pipeline (`ximagesrc`, `pipewiresrc`) | Capture and encoding would share one graph and its failure modes |
| Compositor protocols as the first choice | They work on part of the compositors only |
| Portal on X11 as well | A consent dialog for each capture and no window list, although X11 grants direct access |
| Plugin system | No third-party extension requirement; adds ABI and security surface |

## References

1. Mutter release notes: <https://gitlab.gnome.org/GNOME/mutter/-/blob/main/NEWS>
2. KDE, "Going all-in on a Wayland future": <https://blogs.kde.org/2025/11/26/going-all-in-on-a-wayland-future/>
3. xdg-desktop-portal-xapp interface list: <https://github.com/linuxmint/xdg-desktop-portal-xapp/blob/HEAD/data/xapp.portal>
4. ScreenCast portal documentation: <https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.ScreenCast.html>
