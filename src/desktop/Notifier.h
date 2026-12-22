// SPDX-License-Identifier: MIT
/// \file Notifier.h
/// \brief Desktop notifications through org.freedesktop.Notifications.
#pragma once

#include <QString>

namespace lcs {

/// Fire-and-forget: a missing notification daemon is logged, never fatal.
void sendDesktopNotification(const QString& title, const QString& body);

} // namespace lcs
