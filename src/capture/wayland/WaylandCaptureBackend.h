// SPDX-License-Identifier: MIT
/// \file WaylandCaptureBackend.h
/// \brief Capture through compositor protocols, without a portal.
#pragma once

#include "capture/interfaces/CaptureBackend.h"

namespace lcs {

/// Works on compositors that offer wlr-screencopy-unstable-v1 (Sway, Hyprland,
/// other wlroots compositors) or ext-image-copy-capture-v1. The compositor decides
/// which clients may bind these protocols; GNOME and KDE Plasma do not offer them.
[[nodiscard]] Result<std::unique_ptr<ICaptureBackend>> createWaylandCaptureBackend();

} // namespace lcs
