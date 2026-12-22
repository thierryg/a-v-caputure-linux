// SPDX-License-Identifier: MIT
#include "desktop/SingleInstance.h"

#include "core/Logger.h"
#include "core/ProjectInfo.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusReply>
#include <QStringList>

namespace lcs {
namespace {
constexpr int kForwardTimeoutMs = 5000;
}

bool SingleInstance::isKnownAction(const QString& action) {
    static const QStringList actions{QStringLiteral("show"),
                                     QStringLiteral("settings"),
                                     QStringLiteral("capture-menu"),
                                     QStringLiteral("capture-default"),
                                     QStringLiteral("capture-desktop"),
                                     QStringLiteral("capture-monitor"),
                                     QStringLiteral("capture-region"),
                                     QStringLiteral("capture-window"),
                                     QStringLiteral("capture-active-window"),
                                     QStringLiteral("record-toggle"),
                                     QStringLiteral("record-stop"),
                                     QStringLiteral("record-pause")};
    return actions.contains(action);
}

bool SingleInstance::acquire() {
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        logWarning("desktop.instance", "no session bus; single-instance control is disabled");
        return true;
    }
    // The object comes first: whoever sees the name must be able to call it.
    const QString path = QLatin1String(project::kDBusPath);
    if (!bus.registerObject(path, this, QDBusConnection::ExportScriptableSlots)) {
        logWarning("desktop.instance", "cannot export the control object");
    }
    if (!bus.registerService(QLatin1String(project::kApplicationId))) {
        bus.unregisterObject(path);
        return false;
    }
    return true;
}

bool SingleInstance::forward(const QString& action) {
    // A private connection. The shared session bus must not be opened here: main() calls this
    // with a short-lived QCoreApplication, and Qt would never deliver incoming calls on a shared
    // connection that was created before the final application object.
    const QString connection = QStringLiteral("lcs-forward");
    bool accepted = false;
    {
        auto bus = QDBusConnection::connectToBus(QDBusConnection::SessionBus, connection);
        const QString service = QLatin1String(project::kApplicationId);
        if (bus.isConnected() && bus.interface()->isServiceRegistered(service)) {
            auto call = QDBusMessage::createMethodCall(service, QLatin1String(project::kDBusPath),
                                                       service, QStringLiteral("Activate"));
            call << action;
            const QDBusReply<bool> reply = bus.call(call, QDBus::Block, kForwardTimeoutMs);
            accepted = reply.isValid() && reply.value();
        }
    }
    QDBusConnection::disconnectFromBus(connection);
    return accepted;
}

bool SingleInstance::Activate(const QString& action) {
    if (!isKnownAction(action)) {
        logWarning("desktop.instance", "rejected an unknown remote action");
        return false;
    }
    // Queued: the caller must not wait for the capture to finish.
    QMetaObject::invokeMethod(
        this, [this, action] { emit actionRequested(action); }, Qt::QueuedConnection);
    return true;
}

} // namespace lcs
