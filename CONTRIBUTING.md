# Contributing

1. Read [Development](docs/DEVELOPMENT.md) and [Architecture](docs/ARCHITECTURE.md).
2. Create a branch with one subject.
3. Run `make format lint test test-asan test-tsan`.
4. Describe the reason for the change, and add a line to `CHANGELOG.md`.

Rules:

- No code may be copied from GPL projects; the license of this project is MIT.
- Consent dialogs of Wayland must never be bypassed.
- A feature that cannot work on a system is disabled with an explanation, never hidden or simulated.
- An important decision needs a record in `docs/adr`.
- A test that did not run is reported as skipped, not as passed.
