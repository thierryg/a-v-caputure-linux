#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# Prints what the installer needs to know as shell assignments: KEY='value'.
set -euo pipefail
(
    # shellcheck source=/dev/null
    . "${LCS_OS_RELEASE:-/etc/os-release}" 2>/dev/null || true
    session=${XDG_SESSION_TYPE:-}
    [[ $session == x11 || $session == wayland ]] ||
        if [[ -n ${WAYLAND_DISPLAY:-} ]]; then session=wayland; elif [[ -n ${DISPLAY:-} ]]; then session=x11; else session=none; fi
    emit() { printf "%s=%q\n" "$1" "$2"; }
    emit DISTRIBUTION "${PRETTY_NAME:-${NAME:-unknown}}"
    emit DISTRIBUTION_ID "${ID:-unknown}"
    emit VERSION "${VERSION_ID:-rolling}"
    emit CODENAME "${VERSION_CODENAME:-}"
    emit KERNEL "$(uname -r)"
    emit ARCHITECTURE "$(uname -m)"
    emit DESKTOP "${XDG_CURRENT_DESKTOP:-${DESKTOP_SESSION:-unknown}}"
    emit DISPLAY_SERVER "$session"
)
