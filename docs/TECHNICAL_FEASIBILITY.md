# Technical feasibility

Which requirement is possible on which display system, and why. This is a summary of the research documents and of tests with the implementation.

| Requirement | X11 | Wayland | Reason |
|---|---|---|---|
| Image and video of a monitor | Possible | Possible with consent | ScreenCast and Screenshot portals; native protocols |
| Image and video of a region | Possible | Possible: a monitor is approved and cropped | The ScreenCast portal has no region source |
| Video of all monitors in one picture | Possible | Native protocols only | A portal stream is one monitor or window |
| Window chosen by the program | Possible | `ext-foreign-toplevel-list` only | Clients cannot see each other |
| Window chosen by the user | Possible | Possible | Portal dialog |
| Active window | Possible | **Not possible** | No protocol reveals the focus |
| Capture without a dialog | Possible | Only if the compositor offers it | Security model |
| Highlight clicks | Possible | **Not possible** | Input of other programs is private |
| Global shortcuts | Possible | Portal on some desktops; otherwise desktop settings | `GlobalShortcuts` is not implemented everywhere |
| Sound of the system | Possible | Possible | Independent of the display; ALSA alone needs `snd-aloop` |
| Sound of one application | Possible | Possible | PulseAudio, PipeWire, or JACK |

## Risks

| Risk | Effect | Answer |
|---|---|---|
| Desktops drop X11 | The X11 backend loses importance | The portal backend is complete and is the default on Wayland |
| `wlr-screencopy` disappears | Native capture on older protocols ends | `ext-image-copy-capture` is preferred already |
| Portal without ScreenCast | No video there on Wayland | Native protocols, and an explanation |
| FFmpeg without x264 or x265 | Fewer codecs | Detection by a test encode, alternatives |
| Changes in FFmpeg interfaces | Build failure | Versions 4.4 and later are handled in the code |

Sources: [Wayland](WAYLAND_ECOSYSTEM_ANALYSIS.md), [X11](X11_ECOSYSTEM_ANALYSIS.md), [Architecture comparison](ARCHITECTURE_COMPARISON.md).
