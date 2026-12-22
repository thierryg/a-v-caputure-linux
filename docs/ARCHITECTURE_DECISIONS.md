# Architecture decisions

Each record explains one decision, its reasons, and its consequences.

| Record | Subject | Decision |
|---|---|---|
| [ADR-0001](adr/ADR-0001-capture-backend-architecture.md) | Capture backend architecture | Abstract factories for X11, portal, and native Wayland; push interface; capture separate from encoding |
| [ADR-0002](adr/ADR-0002-backend-selection.md) | Backend selection | Fixed order, forced choice without fallback, XWayland never automatic |
| [ADR-0003](adr/ADR-0003-audio-backends.md) | Audio backends | PulseAudio, PipeWire, JACK, ALSA behind one interface |
| [ADR-0004](adr/ADR-0004-dependency-target.md) | Dependency target | Every target depends on `deps` |
| [ADR-0005](adr/ADR-0005-error-model.md) | Error model | `Result<T>`, stable codes, no exceptions across layers |
| [ADR-0006](adr/ADR-0006-logging.md) | Logging | One structured logger; syslog for `/var/log` |
| [ADR-0007](adr/ADR-0007-system-integration.md) | System integration | Root actions in one optional script |

## Smaller decisions

| Decision | Reason |
|---|---|
| C++20 and Qt 6 Widgets | See [Programming language comparison](PROGRAMMING_LANGUAGE_COMPARISON.md) and [Recommended technology stack](RECOMMENDED_TECHNOLOGY_STACK.md) |
| FFmpeg libraries instead of the `ffmpeg` program | Exact time stamps, typed errors, no parsing of text output |
| JSON settings | Readable, and unknown keys survive a downgrade |
| MIT license | No GPL code is included. A binary that is linked to a GPL build of FFmpeg is covered by the GPL as a whole; see [License analysis](OPEN_SOURCE_LICENSE_ANALYSIS.md) |

## New records

Copy an existing file, use the next number, and add a line to the table. An accepted record is not rewritten when a decision changes; a new record replaces it.
