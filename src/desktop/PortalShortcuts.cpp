// SPDX-License-Identifier: MIT
#include "desktop/PortalShortcuts.h"

#include "core/Logger.h"

#include <QDBusArgument>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QKeySequence>
#include <QStringList>

namespace lcs {

/// D-Bus type (sa{sv}).
struct PortalShortcutEntry {
    QString id;
    QVariantMap properties;
};

QDBusArgument& operator<<(QDBusArgument& argument, const PortalShortcutEntry& entry) {
    argument.beginStructure();
    argument << entry.id << entry.properties;
    argument.endStructure();
    return argument;
}
const QDBusArgument& operator>>(const QDBusArgument& argument, PortalShortcutEntry& entry) {
    argument.beginStructure();
    argument >> entry.id >> entry.properties;
    argument.endStructure();
    return argument;
}

} // namespace lcs

Q_DECLARE_METATYPE(lcs::PortalShortcutEntry)

namespace lcs {

QString toPortalTrigger(const QString& sequence) {
    QStringList parts;
    for (const QString& part : sequence.split(QLatin1Char('+'), Qt::SkipEmptyParts)) {
        if (part == QLatin1String("Meta"))
            parts << QStringLiteral("LOGO");
        else if (part == QLatin1String("Ctrl"))
            parts << QStringLiteral("CTRL");
        else if (part == QLatin1String("Shift"))
            parts << QStringLiteral("SHIFT");
        else if (part == QLatin1String("Alt"))
            parts << QStringLiteral("ALT");
        else
            parts << (part.size() == 1 ? part.toLower() : part);
    }
    return parts.join(QLatin1Char('+'));
}

PortalShortcuts::PortalShortcuts() {
    qDBusRegisterMetaType<PortalShortcutEntry>();
    qDBusRegisterMetaType<QList<PortalShortcutEntry>>();
    client_.bus().connect(QLatin1String(portal::kService), QLatin1String(portal::kPath),
                          QLatin1String(portal::kGlobalShortcuts), QStringLiteral("Activated"),
                          this, SLOT(onActivated(QDBusMessage)));
}

PortalShortcuts::~PortalShortcuts() {
    worker_ = {}; // Requests a stop and joins.
    closeSession();
}

void PortalShortcuts::closeSession() {
    if (!session_.path().isEmpty()) {
        client_.bus().send(QDBusMessage::createMethodCall(
            QLatin1String(portal::kService), session_.path(),
            QStringLiteral("org.freedesktop.portal.Session"), QStringLiteral("Close")));
        session_ = QDBusObjectPath();
    }
}

std::map<QString, QString>
PortalShortcuts::setBindings(const std::vector<ShortcutBinding>& bindings) {
    worker_ = {};
    closeSession();
    QList<PortalShortcutEntry> entries;
    for (const auto& binding : bindings) {
        if (!binding.sequence.isEmpty()) {
            entries.append(
                {binding.action,
                 {{QStringLiteral("description"), binding.description},
                  {QStringLiteral("preferred_trigger"), toPortalTrigger(binding.sequence)}}});
        }
    }
    if (entries.isEmpty()) {
        return {};
    }
    // Conflicts are resolved by the desktop dialog, so nothing can fail synchronously.
    worker_ = std::jthread([this, entries](const std::stop_token& stop) {
        portal::PortalClient client;
        const QString interface = QLatin1String(portal::kGlobalShortcuts);
        const auto created = client.request(
            interface, QStringLiteral("CreateSession"), {},
            {{QStringLiteral("session_handle_token"), portal::PortalClient::newToken()}}, stop,
            portal::kProtocolTimeout);
        if (!created) {
            logError("desktop.shortcuts", created.error());
            return;
        }
        const QDBusObjectPath session(created->value(QStringLiteral("session_handle")).toString());
        QMetaObject::invokeMethod(
            this, [this, session] { session_ = session; }, Qt::QueuedConnection);
        const auto bound =
            client.request(interface, QStringLiteral("BindShortcuts"),
                           {QVariant::fromValue(session), QVariant::fromValue(entries), QString()},
                           {}, stop, portal::kInteractiveTimeout);
        if (!bound) {
            logError("desktop.shortcuts", bound.error());
        }
    });
    return {};
}

void PortalShortcuts::onActivated(const QDBusMessage& message) {
    // Arguments: session handle, shortcut id, timestamp, options.
    const auto arguments = message.arguments();
    if (arguments.size() < 2) {
        return;
    }
    const auto session = arguments[0].value<QDBusObjectPath>();
    logDebug("desktop.shortcuts", "portal shortcut activated",
             {{"ours", session == session_ ? "yes" : "no"}});
    if (session == session_) {
        emit activated(arguments[1].toString());
    }
}

Result<std::unique_ptr<IGlobalShortcuts>> createPortalShortcuts() {
    if (portal::PortalClient().version(QLatin1String(portal::kGlobalShortcuts)) == 0) {
        return Error(ErrorCode::PortalUnavailable,
                     "the desktop does not implement the GlobalShortcuts portal");
    }
    return std::unique_ptr<IGlobalShortcuts>(std::make_unique<PortalShortcuts>());
}

} // namespace lcs
