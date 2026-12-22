# ADR-0005: Result type instead of exceptions

- **Status:** Accepted
- **Date:** 2026-12-22

## Context

Capture code calls C libraries on several threads, and many failures are normal: a declined dialog, a closed window, a missing encoder.

## Decision

Fallible functions return `Result<T>` or `Status`, marked `[[nodiscard]]`. An `Error` has a stable `ErrorCode` and an English message for logs. No exception crosses a layer.

## Rationale

- The compiler warns when an error is ignored.
- An exception must not pass through a C callback.
- A stable code can be translated, tested, and mapped to a category.
- `std::expected` needs C++23, which GCC 11 on Ubuntu 22.04 does not have.

## Consequences

- `Result<T>` can become an alias of `std::expected` later.
- Adding an `ErrorCode` requires a translated text in `src/gui/Text.cpp`.
