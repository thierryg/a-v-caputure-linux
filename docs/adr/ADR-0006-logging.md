# ADR-0006: One process-wide logger

- **Status:** Accepted
- **Date:** 2026-12-22

## Context

Log records originate in C callbacks and threads that have no access to injected objects.

## Decision

`Logger` is the only singleton. Records are structured (component, message, fields) and go to sinks: standard error, syslog, an optional personal file, and a ring buffer for the Diagnostics page.

## Rationale

- Syslog reaches journald, rsyslog, and syslog-ng without privileges. The system then writes `/var/log/linux-capture-studio`, and logrotate rotates it.
- The program never needs write access to `/var/log`.

## Consequences

- Pixels and samples must never be passed to the logger.
- Tests that check logging must remove their sinks.
