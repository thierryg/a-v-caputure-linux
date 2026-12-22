// SPDX-License-Identifier: MIT
/// \file BackendSelector.h
/// \brief Chooses the capture backend for the current session.
#pragma once

#include "capture/interfaces/CaptureBackend.h"
#include "platform/Environment.h"

#include <functional>

namespace lcs {

/// Constructors of the known backends; tests substitute fakes.
struct BackendFactories {
    using Factory = std::function<Result<std::unique_ptr<ICaptureBackend>>()>;
    Factory x11;
    Factory portal;
    Factory wayland;
    Factory xwayland;
};

/// Automatic selection:
/// - X11 session: native X11, then the portal.
/// - Wayland session: the portal (it asks for consent and works on every desktop),
///   then the compositor protocols. XWayland is never chosen automatically because
///   it shows X11 clients only and would yield misleading black areas.
///
/// An explicit \p preference is honored without a fallback, so that a failure is visible.
[[nodiscard]] Result<std::unique_ptr<ICaptureBackend>>
selectBackend(SessionType session, BackendPreference preference, const BackendFactories& factories);

} // namespace lcs
