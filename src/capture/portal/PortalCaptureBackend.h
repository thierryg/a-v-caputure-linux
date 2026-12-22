// SPDX-License-Identifier: MIT
/// \file PortalCaptureBackend.h
/// \brief Capture backend for Wayland sessions, based on XDG Desktop Portal.
#pragma once

#include "capture/interfaces/CaptureBackend.h"

namespace lcs {

/// \param monitors layout in logical coordinates, taken on the GUI thread by the caller:
///        portals do not expose a monitor list.
[[nodiscard]] Result<std::unique_ptr<ICaptureBackend>>
createPortalCaptureBackend(std::vector<MonitorInfo> monitors);

} // namespace lcs
