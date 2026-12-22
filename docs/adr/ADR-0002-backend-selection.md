# ADR-0002: Capture backend selection

- **Status:** Accepted
- **Date:** 2026-12-22

## Context

A session may offer several ways to capture. Users want one that works; experts want control. The project owner requires that no available technology is left out.

## Decision

`selectBackend()` tries candidates in a fixed order: X11 then portal in an X11 session; portal then native protocols in a Wayland session. The setting `capture.backend` and the option `--backend` force one of `x11`, `portal`, `wayland`, or `xwayland`, without a fallback.

## Rationale

- The portal comes first on Wayland because it works on every major desktop and always asks for consent.
- Native protocols come second. They serve compositors without a ScreenCast portal, and they permit several monitors in one video.
- XWayland gives black areas for native Wayland windows. An automatic choice would look like a defect.
- A forced backend that silently changed to another one would make problem reports useless.

## Consequences

- Capabilities differ between backends, so the interface depends on the `CapabilityMatrix` only.
- The choice is made at startup; a change needs a restart.
