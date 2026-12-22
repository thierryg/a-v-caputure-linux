// SPDX-License-Identifier: MIT
/// \file X11CaptureBackend.h
/// \brief Capture backend for X.Org sessions.
#pragma once

#include "capture/interfaces/CaptureBackend.h"

namespace lcs {

/// \param display X display name; empty uses $DISPLAY.
/// \param name reported to the user; "XWayland" when the X server is nested in Wayland,
///        in which case only the content of X11 clients is visible.
[[nodiscard]] Result<std::unique_ptr<ICaptureBackend>>
createX11CaptureBackend(const std::string& display = {}, const std::string& name = "X11");

} // namespace lcs
