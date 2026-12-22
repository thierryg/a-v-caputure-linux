// SPDX-License-Identifier: MIT
#include "capture/portal/PortalClient.h"

#include "core/Logger.h"

#include <QDBusMessage>
#include <QDBusReply>
#include <QDBusVariant>
#include <QEventLoop>
#include <QRandomGenerator>
#include <QTimer>

namespace lcs::portal {
namespace {

constexpr int kStopPollMs = 50;
constexpr int kPropertyTimeoutMs = 3000;

} // namespace

PortalClient::PortalClient(QDBusConnection bus) : bus_(std::move(bus)) {}

QString PortalClient::newToken() {
    return QStringLiteral("lcs%1").arg(QRandomGenerator::system()->generate64(), 0, 16);
}

QVariant PortalClient::property(const QString& interface, const QString& name) const {
    auto message = QDBusMessage::createMethodCall(QLatin1String(kService), QLatin1String(kPath),
                                                  QStringLiteral("org.freedesktop.DBus.Properties"),
                                                  QStringLiteral("Get"));
    message << interface << name;
    const QDBusReply<QDBusVariant> reply = bus_.call(message, QDBus::Block, kPropertyTimeoutMs);
    return reply.isValid() ? reply.value().variant() : QVariant();
}

uint PortalClient::version(const QString& interface) const {
    return property(interface, QStringLiteral("version")).toUInt();
}

Result<QVariantMap> PortalClient::request(const QString& interface, const QString& method,
                                          QVariantList arguments, QVariantMap options,
                                          std::stop_token stop, std::chrono::milliseconds timeout) {
    if (!bus_.isConnected()) {
        return Error(ErrorCode::PortalUnavailable, "the D-Bus session bus is not available");
    }
    // Subscribing before the call avoids the race in which the Response signal
    // is emitted before the method returns. The object path is predictable.
    const QString token = newToken();
    const QString sender = bus_.baseService().mid(1).replace(QLatin1Char('.'), QLatin1Char('_'));
    const QString expectedPath =
        QStringLiteral("/org/freedesktop/portal/desktop/request/%1/%2").arg(sender, token);
    const QString requestInterface = QStringLiteral("org.freedesktop.portal.Request");
    const QString signal = QStringLiteral("Response");

    ResponseReceiver receiver;
    QEventLoop loop;
    QObject::connect(&receiver, &ResponseReceiver::finished, &loop, &QEventLoop::quit);
    const auto subscribe = [&](const QString& path) {
        return bus_.connect(QLatin1String(kService), path, requestInterface, signal, &receiver,
                            SLOT(onResponse(uint, QVariantMap)));
    };
    if (!subscribe(expectedPath)) {
        return Error(ErrorCode::PortalUnavailable, "cannot subscribe to portal responses");
    }

    options.insert(QStringLiteral("handle_token"), token);
    arguments.append(options);
    auto message = QDBusMessage::createMethodCall(QLatin1String(kService), QLatin1String(kPath),
                                                  interface, method);
    message.setArguments(arguments);
    const QDBusReply<QDBusObjectPath> reply =
        bus_.call(message, QDBus::Block,
                  static_cast<int>(std::chrono::milliseconds(kProtocolTimeout).count()));
    if (!reply.isValid()) {
        return Error(ErrorCode::PortalUnavailable,
                     (interface + QLatin1Char('.') + method + QStringLiteral(" failed: ") +
                      reply.error().message())
                         .toStdString());
    }
    const QString actualPath = reply.value().path();
    if (actualPath != expectedPath) { // Portals older than version 0.9.
        subscribe(actualPath);
    }

    if (!receiver.answered()) {
        QTimer stopPoll;
        QObject::connect(&stopPoll, &QTimer::timeout, &loop, [&] {
            if (stop.stop_requested()) {
                loop.quit();
            }
        });
        stopPoll.start(kStopPollMs);
        QTimer::singleShot(timeout, &loop, &QEventLoop::quit);
        loop.exec();
    }
    if (!receiver.answered()) {
        // Withdraw the dialog that is still on screen.
        bus_.send(QDBusMessage::createMethodCall(QLatin1String(kService), actualPath,
                                                 requestInterface, QStringLiteral("Close")));
        return stop.stop_requested()
                   ? Error(ErrorCode::Cancelled, "the portal request was cancelled")
                   : Error(ErrorCode::Timeout,
                           (method + QStringLiteral(": no answer from the portal")).toStdString());
    }
    logDebug("capture.portal", "portal response",
             {{"method", method.toStdString()}, {"response", std::to_string(receiver.response())}});
    switch (receiver.response()) {
    case 0:
        return receiver.results();
    case 1:
        return Error(ErrorCode::Cancelled, "the user dismissed the permission dialog");
    default:
        return Error(ErrorCode::PermissionDenied,
                     (method + QStringLiteral(" was refused by the portal")).toStdString());
    }
}

} // namespace lcs::portal
