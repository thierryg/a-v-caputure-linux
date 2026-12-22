# ADR-0004: A deps target before every other target

- **Status:** Accepted
- **Date:** 2026-12-22

## Context

The program must build on many distributions whose package names differ.

## Decision

`make deps` and the CMake target `deps` run `scripts/install-deps.sh`, which detects family and release, and asks before it installs. Every other target depends on it. `LCS_MANAGE_DEPS=OFF` removes the target.

## Rationale

- One command builds the program on a new computer.
- Probes look for programs and pkg-config modules, not package names, so a manually installed library counts.
- The check is fast when nothing is missing.

## Consequences

- `deps` is included before `project()`, because even the compiler may be missing.
- Distribution packages must set `LCS_MANAGE_DEPS=OFF`: a package build must not install anything.
