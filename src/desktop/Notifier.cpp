// SPDX-License-Identifier: MIT
#include "desktop/Notifier.h"

#include "core/Logger.h"
#include "core/ProjectInfo.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QVariantMap>

namespace lcs {

void sendDesktopNotification(const QString& title, const QString& body) {
    constexpr int kExpireDefault = -1;
    const QString service = QStringLiteral("org.freedesktop.Notifications");
    auto message =
        QDBusMessage::createMethodCall(service, QStringLiteral("/org/freedesktop/Notifications"),
                                       service, QStringLiteral("Notify"));
    // The body may contain a file name, and servers interpret markup in it.
    message << QLatin1String(project::kName) << 0U << QLatin1String(project::kApplicationId)
            << title << body.toHtmlEscaped() << QStringList()
            << QVariantMap{{QStringLiteral("desktop-entry"), QLatin1String(project::kExecutable)}}
            << kExpireDefault;
    if (!QDBusConnection::sessionBus().send(message)) {
        logWarning("desktop.notify", "cannot send a notification: no session bus");
    }
}

} // namespace lcs
