# ADR-0007: System-wide changes are optional and separate

- **Status:** Accepted
- **Date:** 2026-12-22

## Context

A log file in `/var/log` and an AppArmor profile need root. The program itself must not.

## Decision

`scripts/system-integration.sh` contains every action that needs root. The installer asks before it calls the script with `sudo`; packages ship it but do not run it.

## Rationale

- One small script can be reviewed.
- Users without root rights lose nothing else.
- The profile uses the real path of the installed program.

## Consequences

- AppArmor protects only on distributions that enable it. There is no SELinux profile.
- A custom capture folder may need a local rule.
