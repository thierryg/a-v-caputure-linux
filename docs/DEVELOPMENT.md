# Development

## Build variants

| Command | Directory | Content |
|---|---|---|
| `make` | `build/release` | Optimized |
| `make debug` | `build/debug` | Symbols, no optimization |
| `make asan` | `build/asan` | Symbols, libasan with leak detection, UBSan |
| `make tsan` | `build/tsan` | ThreadSanitizer |
| `make coverage` | `build/coverage` | Coverage counters |

`make run-asan` starts the program with leak detection; the report appears on exit. The same presets are available through `cmake --preset NAME`.

## Without root

`scripts/bootstrap-sysroot.sh` unpacks development packages into a directory on Debian and Ubuntu. Use it with `make LCS_SYSROOT=DIR`.

## Source tree

| Directory | Content |
|---|---|
| `src` | Program, one directory per layer; see [Architecture](ARCHITECTURE.md) |
| `tests` | Tests and private sessions |
| `resources` | Icons, translations, menu entry, manual page |
| `packaging` | DEB, RPM, Arch, Gentoo, Flatpak, Snap, AppArmor, log rules |
| `protocols` | Wayland protocol descriptions |
| `scripts` | Dependencies, installation, packages, documentation |
| `docs` | Documentation; `docs/pdf` is generated |

## Conventions

- `make format` applies `.clang-format`; `make lint` must report nothing.
- Return `Result<T>` for a failure and write the reason in English.
- Own C resources through the types in `src/core/Handle.h`.
- Start threads with `std::jthread` and end them with a stop token.
- Hold no lock while calling a foreign interface.
- Explain *why* in a comment; the code says *what*.

## Tasks

| Task | Steps |
|---|---|
| New setting | Field in `Settings`, line in `visitSettings()`, control in `SettingsPage`, row in [Configuration](CONFIGURATION.md) — a test compares the last two |
| New dependency | Row in `scripts/install-deps.sh`, module in `cmake/Dependencies.cmake`, package files |
| New screenshots of the documentation | `scripts/update-screenshots.sh build/release/src/linux-capture-studio` |
| New PDF files | `make docs` |
| Release | Version in `CMakeLists.txt` and `packaging`, `CHANGELOG.md`, `make test package docs` |
