// SPDX-License-Identifier: MIT
/// \file Autostart.h
/// \brief Session startup through the XDG Autostart specification.
#pragma once

#include "core/Result.h"

#include <QString>

namespace lcs {

/// Per-user entry that starts the tray icon when the desktop session opens.
class Autostart {
public:
    /// $XDG_CONFIG_HOME/autostart/<application id>.desktop
    [[nodiscard]] static QString entryPath();
    [[nodiscard]] static bool isEnabled();
    [[nodiscard]] static Status setEnabled(bool enabled);
};

} // namespace lcs
