# Open Source License Analysis

Research date: 2026-12-22.

> This document is an engineering summary, **not legal advice.** Ask a lawyer before a commercial release.

## 1. Four different activities

| Activity | What it means | Effect on MIT source code |
| --- | --- | --- |
| Studying | Reading code to understand it | None by itself |
| Reusing concepts | Writing new code from an understood idea | Normally none; copyright protects expression |
| Linking | Using a library through its API | Depends on the library license; affects binaries |
| Copying | Moving code or translating it line by line | The original license applies to that code |

Rules for contributors:

1. Do not paste code from GPL projects into this repository.
2. Do not translate a GPL file from Rust or C into C++. A translation can be a derivative work.
3. Take notes about behavior and interfaces, close the source, and then write new code.
4. Name the project that inspired an idea in the design documents.

## 2. MIT code with GPL and LGPL components

- The FSF lists the Expat license, commonly called MIT, as compatible with the GPL [1].
- **GPL library:** linking creates a combined work, for static and dynamic linking alike [2]. The project source stays MIT, but the distributed binary must follow the GPL.
- **LGPL library, dynamic linking:** if the library is already on the user's computer, its source does not need to be shipped. Anyone who ships the library must also provide its source [2].
- **LGPL library, static linking:** the distributor must also provide the application in object form, so that the user can relink it [2].

```mermaid
flowchart TB
    A[Library to add] --> B{License?}
    B -->|MIT, BSD, similar| C[Use it and keep the notices]
    B -->|LGPL| D{Linking?}
    D -->|Dynamic| E[Keep notices, allow replacement]
    D -->|Static| F[Avoid: relink duties]
    B -->|GPL| G[Binary follows the GPL: decide explicitly]
    B -->|Unclear| H[Stop and review]
```

## 3. Dynamic linking, static linking, and bundling

| Distribution form | Main duties |
| --- | --- |
| Distribution package with system libraries | Declare dependencies; ship the project's own notices |
| AppImage or archive with bundled libraries | Ship all license texts and provide source for LGPL and GPL parts |
| Flatpak | The runtime carries many libraries; review every bundled module |
| Static binary | Not recommended because of LGPL relinking |

## 4. FFmpeg

FFmpeg is LGPL 2.1 or later by default. Some parts are optional and GPL. If they are used, the GPL applies to all of FFmpeg [3].

| Build option | Resulting license | Examples | Redistribution |
| --- | --- | --- | --- |
| Default | LGPL 2.1 or later | Native encoders | Yes, under the LGPL |
| `--enable-gpl` | GPL 2 or later | libx264, libx265, some filters | Yes, under the GPL |
| `--enable-version3` | Version 3 of the LGPL or GPL | Some Apache 2.0 libraries | Yes, under version 3 |
| `--enable-nonfree` | Not redistributable | Incompatible libraries | **No** |

Source: [4].

- x264 and x265 ship the GPL version 2 text [5][6].
- FFmpeg's checklist for LGPL users asks for a build without `--enable-gpl` and `--enable-nonfree`, dynamic linking, and availability of the source [3].

**Consequence.** The project source can stay MIT. A binary that is distributed together with a GPL build of FFmpeg must be treated as GPL-covered. The project should:

1. Not require a GPL-only encoder. Query encoders at run time.
2. Show the license reported by the loaded FFmpeg in the About dialog.
3. Prefer distribution libraries over a bundled FFmpeg.
4. Publish the exact configure line if it ever bundles FFmpeg.

Which build each distribution ships was `Not verified`. Codec patents are a separate topic and are not covered here.

## 5. GStreamer

The framework uses the LGPL, and plugins can have other licenses [7]. The project faces the same question as with FFmpeg when a plugin wraps a GPL encoder.

## 6. License compatibility matrix

The matrix answers one question: can this MIT project use the component?

| Component license | Copy code into MIT files | Dynamic linking | Static linking | Condition |
| --- | --- | --- | --- | --- |
| MIT, X11 | Yes, keep the notice | Yes | Yes | Include the notice |
| BSD 2- and 3-clause | Yes, keep the notice | Yes | Yes | Include the notice; no endorsement for 3-clause |
| IJG, libpng, libtiff | Yes, keep the notice | Yes | Yes | Follow the documentation rules |
| Apache 2.0 | Separate file and notices | Yes | Yes | Not compatible with GPL 2 [1] |
| MPL 2.0 | Separate files under MPL | Yes | Yes | Not reviewed in detail |
| LGPL 2.1, 3 | No | Yes | Avoid | Source and replacement rights |
| GPL 2, 3 | No | Binary becomes GPL-covered | Binary becomes GPL-covered | Deliberate decision only |
| No license found | No | No | No | Stop |

**Version conflicts.** Qt under LGPL 3 and a GPL library restricted to version 2 may not be combinable in one distributed binary. Check the compatibility matrix in the GPL FAQ [2] before any such combination.

## 7. Third-party inventory

| Library | License | Use | Linking | Source |
| --- | --- | --- | --- | --- |
| Qt 6 | LGPL 3, GPL, or commercial; some modules GPL only | GUI, D-Bus | Dynamic | [8] |
| FFmpeg | LGPL 2.1 or later; GPL with some options | Encoding, muxing | Dynamic | [4] |
| PipeWire | MIT (Expat) | Video streams | Dynamic | [9] |
| libxcb | X11-style permissive license | X11 capture | Dynamic | [10] |
| libpulse | LGPL; see the note below | Audio | Dynamic | [11] |
| libpng | PNG Reference Library License 2 | PNG | Dynamic | [12] |
| libjpeg-turbo | IJG and modified BSD | JPEG | Dynamic | [13] |
| libtiff | libtiff license, permissive | TIFF | Dynamic | [14] |
| libwebp | BSD 3-clause | WebP | Dynamic | [15] |
| libavif | BSD 2-clause; bundled parts differ | AVIF | Dynamic | [16] |
| GoogleTest | BSD 3-clause | Tests only | Not shipped | [17] |

Notes:

- **libpulse.** The PulseAudio license file says that a build with D-Bus support may affect the client library license, depending on the license chosen for libdbus. It leaves the check to the packager [11].
- **Qt.** Use only modules that are available under the LGPL [8].
- The list covers the planned stack. Update it from the real build files before a release.

## 8. Licenses of the studied applications

| License | Projects |
| --- | --- |
| GPL family | Flameshot, Spectacle, Ksnip, ScreenGrab, HotShots, gscreenshot, Shutter, xfce4-screenshooter, GNOME Shell, OBS Studio, Kooha, vokoscreenNG, SimpleScreenRecorder, GPU Screen Recorder, Wayfarer, Peek, Green Recorder, Kazam |
| MIT | wf-recorder, grim, slurp, wlroots |
| Apache 2.0 | wl-screenrec |
| MPL 2.0 | Satty |
| Not classified | maim, recordMyDesktop |

Source: metadata snapshot [18]. Most reference projects use the GPL, so section 1 is the rule that matters most in daily work.

## 9. Review before each release

1. List direct dependencies from the CMake files, and compare them with section 7.
2. List the libraries that the binaries really load: `ldd` or `readelf -d`.
3. For every bundled library, store the license text, version, source URL, and build options.
4. Run `ffmpeg -L` and `ffmpeg -buildconf` on the target build. Record the result.
5. Scan the source tree for foreign copyright notices.
6. Check icons, fonts, and translations as well.
7. Confirm that `LICENSE` and a third-party notice file are in every package.
8. Decide, in writing, the license terms of each binary package.
9. Repeat the full review when a dependency changes its major version.

## References

- [1] GNU license list. <https://www.gnu.org/licenses/license-list.html>
- [2] GNU GPL FAQ. <https://www.gnu.org/licenses/gpl-faq.html>
- [3] FFmpeg License and Legal Considerations. <https://ffmpeg.org/legal.html>
- [4] FFmpeg LICENSE.md. <https://github.com/FFmpeg/FFmpeg/blob/HEAD/LICENSE.md>
- [5] x264 COPYING. <https://code.videolan.org/videolan/x264/-/blob/master/COPYING>
- [6] x265 COPYING. <https://bitbucket.org/multicoreware/x265_git/src/master/COPYING>
- [7] GStreamer licensing advisory. <https://gstreamer.freedesktop.org/documentation/frequently-asked-questions/licensing.html>
- [8] Qt licensing. <https://doc.qt.io/qt-6/licensing.html>
- [9] PipeWire COPYING. <https://gitlab.freedesktop.org/pipewire/pipewire/-/blob/master/COPYING>
- [10] libxcb COPYING. <https://gitlab.freedesktop.org/xorg/lib/libxcb/-/blob/master/COPYING>
- [11] PulseAudio LICENSE. <https://gitlab.freedesktop.org/pulseaudio/pulseaudio/-/blob/master/LICENSE>
- [12] libpng LICENSE. <https://github.com/pnggroup/libpng/blob/libpng16/LICENSE>
- [13] libjpeg-turbo LICENSE.md. <https://github.com/libjpeg-turbo/libjpeg-turbo/blob/HEAD/LICENSE.md>
- [14] libtiff LICENSE.md. <https://gitlab.com/libtiff/libtiff/-/blob/master/LICENSE.md>
- [15] libwebp COPYING. <https://github.com/webmproject/libwebp/blob/HEAD/COPYING>
- [16] libavif LICENSE. <https://github.com/AOMediaCodec/libavif/blob/HEAD/LICENSE>
- [17] GoogleTest LICENSE. <https://github.com/google/googletest/blob/HEAD/LICENSE>
- [18] Repository metadata snapshot, collected 2026-12-22 (see REPOSITORIES.md for the endpoints). <https://docs.github.com/en/rest/repos/repos>
