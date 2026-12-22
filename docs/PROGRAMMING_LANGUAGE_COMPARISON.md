# Programming Language Comparison

Research date: 2026-12-22. The question is limited: which language suits this application, with these libraries, on Linux? No language is best for every project.

## 1. Languages in the ecosystem

| Language | Projects inspected |
| --- | --- |
| C | GNOME Shell (part), xfce4-screenshooter, scrot, xwd, grim, GPU Screen Recorder, recordMyDesktop, OBS Studio core |
| C++ | Spectacle, Flameshot, Ksnip, ScreenGrab, maim, SimpleScreenRecorder, vokoscreenNG, wf-recorder |
| Rust | Kooha, wl-screenrec, Satty |
| Python | gscreenshot, Kazam, Green Recorder |
| Others | Vala: Peek, Wayfarer. Perl: Shutter |

Source: metadata snapshot [1]. All four languages produced working tools, so the choice is about fit.

## 2. Comparison

### 2.1 Runtime properties

| Criterion | C | C++20 | Rust | Python |
| --- | --- | --- | --- | --- |
| Performance | Native code | Native code | Native code | Interpreter; heavy work must run in native libraries |
| Memory safety | Manual | Manual, with RAII and smart pointers | Checked by the compiler in safe code | Managed by the runtime |
| Resource management | Manual cleanup paths | RAII for every handle | Ownership and `Drop` | Context managers |
| Threads | Full control | Full control, standard library support | Data races prevented in safe code | GIL in the default CPython build |

- The C++ Core Guidelines recommend RAII for all resources and say that a raw pointer should not own [2].
- Rust gives memory safety guarantees without a garbage collector [3]. Calls to foreign functions are assumed unsafe and need a safe wrapper [4].
- In default CPython builds, one thread at a time runs Python code. Free-threaded builds exist since Python 3.13 [5].

### 2.2 Interoperability

| Criterion | C | C++20 | Rust | Python |
| --- | --- | --- | --- | --- |
| FFmpeg | Direct | Direct, thin wrappers | Bindings, used by wl-screenrec [6] | Bindings; not examined |
| PipeWire | Direct | Direct | Official bindings marked work in progress [7] | Not verified |
| Wayland | Direct | Direct, generated C code | Mature crates, including a pure Rust backend [8] | Not verified |
| XDG portals | D-Bus library | Qt D-Bus [9] | ASHPD crate [10] | Through D-Bus bindings |
| XCB | Direct | Direct | Not examined | Not examined |

The PipeWire bindings warn: "Expect frequent breakage, bugs and missing features" [7]. Kooha avoids them by using the GStreamer element [11].

### 2.3 GUI and delivery

| Criterion | C | C++20 | Rust | Python |
| --- | --- | --- | --- | --- |
| Native Linux GUI | GTK | Qt or GTK | GTK bindings; CXX-Qt for Qt [12] | Qt for Python, GTK |
| Integration with Qt 6 | No | Native API | Through generated bridges | Official bindings [13] |
| Distribution builds | System libraries | System libraries, CMake packages | Cargo dependencies need vendoring or packaging | Interpreter and modules |
| Unit testing | External frameworks | GoogleTest, Qt Test | Built in | Built in |
| Productivity | Low for GUI code | Medium | Medium; slower at first contact | High for prototypes |
| Long-term maintenance | Discipline needed for ownership | Discipline plus tools | Strong compiler checks | Dynamic typing needs tests |

The productivity and maintenance rows are **analysis**. No study was consulted.

## 3. Fit with this project

The application spends its effort on four tasks:

1. Calling C libraries: FFmpeg, PipeWire, XCB, and libpulse.
2. Running a desktop GUI with settings, translations, and a tray icon.
3. Moving large frames between threads without extra copies.
4. Building on several distributions with system packages.

| Task | C++20 with Qt 6 | Rust | C | Python |
| --- | --- | --- | --- | --- |
| C libraries | Direct | Good, unsafe wrappers needed | Direct | Indirect |
| Qt GUI | Native | Bridge | Not available | Good |
| Frame handling | Good | Good | Good | Must stay native |
| Distribution packages | Good | Acceptable | Good | Good |

## 4. Decision

**C++20 with Qt 6.** Reasons:

- All capture and media libraries can be called without a binding layer.
- Qt 6 covers the GUI, D-Bus, settings, and translations with one toolkit [9].
- C++20 is available in the compilers of the platforms that Qt 6 supports, which start at GCC 10 [14]. C++23 library features are less evenly available, so C++20 is the safer baseline. **Analysis:** check each feature against GCC 11, the version listed for Ubuntu 22.04.
- Several mature projects in this field use the same combination [15][16][17].

Costs that the project accepts:

- C++ does not prevent use-after-free or data races. Sanitizers, static analysis, and tests must compensate.
- Build times are longer than in C.

**Rust would be a reasonable alternative** for a GTK application or for a command-line recorder, as Kooha and wl-screenrec show. It loses here because of the Qt requirement and the state of the PipeWire bindings.

## 5. C libraries behind C++ adapters

The Core Guidelines advise C++ in the calling code when an interface must be C [2]. The rule for this project:

```mermaid
flowchart LR
    APP[Application logic: C++ only] --> IF[C++ interfaces]
    IF --> AD[Adapters]
    AD --> C1[libavcodec and libavformat]
    AD --> C2[libpipewire]
    AD --> C3[libxcb]
    AD --> C4[libpulse]
```

1. Each C handle has one owner: a small RAII class, or `std::unique_ptr` with a custom deleter.
2. C headers stay in the adapter source files.
3. C error codes become typed errors at the border.
4. Exceptions never cross a C callback.
5. Application logic can be tested with fake adapters.

See [Architecture](ARCHITECTURE.md) for the implementation.

## References

- [1] Repository metadata snapshot, collected 2026-12-22 (see REPOSITORIES.md for the endpoints). <https://docs.github.com/en/rest/repos/repos>
- [2] C++ Core Guidelines (P.8, R.1, R.3, CP.2, CP.20, E.6, CPL.3). <https://isocpp.github.io/CppCoreGuidelines/CppCoreGuidelines>
- [3] The Rust Programming Language: Ownership. <https://doc.rust-lang.org/book/ch04-00-understanding-ownership.html>
- [4] The Rustonomicon: Foreign Function Interface. <https://doc.rust-lang.org/nomicon/ffi.html>
- [5] Python threading documentation (GIL). <https://docs.python.org/3/library/threading.html>
- [6] wl-screenrec, Cargo.toml. <https://github.com/rosalyntg/wl-screenrec/blob/HEAD/Cargo.toml>
- [7] pipewire-rs README. <https://gitlab.freedesktop.org/pipewire/pipewire-rs/-/blob/main/README.md>
- [8] wayland-rs README. <https://github.com/Smithay/wayland-rs/blob/HEAD/README.md>
- [9] Qt D-Bus. <https://doc.qt.io/qt-6/qtdbus-index.html>
- [10] ASHPD README. <https://github.com/bilelmoussaoui/ashpd/blob/HEAD/README.md>
- [11] Kooha, src/pipeline.rs. <https://github.com/SeaDve/Kooha/blob/HEAD/src/pipeline.rs>
- [12] CXX-Qt README. <https://github.com/KDAB/cxx-qt/blob/HEAD/README.md>
- [13] Qt for Python. <https://doc.qt.io/qtforpython-6/>
- [14] Qt for Linux: supported platforms. <https://doc.qt.io/qt-6/linux.html>
- [15] Flameshot, CMakeLists.txt. <https://github.com/flameshot-org/flameshot/blob/HEAD/CMakeLists.txt>
- [16] KDE Spectacle, CMakeLists.txt. <https://invent.kde.org/plasma/spectacle/-/blob/master/CMakeLists.txt>
- [17] vokoscreenNG, src/vokoscreenNG.pro. <https://github.com/vkohaupt/vokoscreenNG/blob/3.0/src/vokoscreenNG.pro>
