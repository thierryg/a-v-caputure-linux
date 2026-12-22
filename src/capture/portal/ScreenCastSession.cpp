// SPDX-License-Identifier: MIT
#include "capture/portal/ScreenCastSession.h"

#include "core/Logger.h"

#include <QCoreApplication>
#include <QDBusArgument>
#include <QDBusMessage>
#include <QDBusReply>
#include <QDBusUnixFileDescriptor>
#include <fcntl.h>

namespace lcs::portal {
namespace {

const QString kSessionInterface = QStringLiteral("org.freedesktop.portal.Session");

/// Reads an "(ii)" structure.
std::optional<std::pair<int, int>> readPair(const QVariant& value) {
    if (!value.canConvert<QDBusArgument>()) {
        return std::nullopt;
    }
    const auto argument = value.value<QDBusArgument>();
    if (argument.currentType() != QDBusArgument::StructureType) {
        return std::nullopt;
    }
    int first = 0;
    int second = 0;
    argument.beginStructure();
    argument >> first >> second;
    argument.endStructure();
    return std::pair{first, second};
}

/// Parses "streams", of D-Bus type a(ua{sv}), and returns the first entry.
std::optional<ScreenCastStream> firstStream(const QVariant& value) {
    if (!value.canConvert<QDBusArgument>()) {
        return std::nullopt;
    }
    const auto argument = value.value<QDBusArgument>();
    if (argument.currentType() != QDBusArgument::ArrayType) {
        return std::nullopt;
    }
    std::optional<ScreenCastStream> stream;
    argument.beginArray();
    if (!argument.atEnd()) {
        QVariantMap properties;
        stream.emplace();
        argument.beginStructure();
        argument >> stream->nodeId >> properties;
        argument.endStructure();
        if (const auto p = readPair(properties.value(QStringLiteral("position")))) {
            stream->position = Point{p->first, p->second};
        }
        if (const auto s = readPair(properties.value(QStringLiteral("size")))) {
            stream->size = Size{s->first, s->second};
        }
    }
    argument.endArray();
    return stream;
}

} // namespace

ScreenCastSessionPtr makeScreenCastSession(const PortalClient& client) {
    ScreenCastSessionPtr session(new ScreenCastSession(client));
    if (const auto* application = QCoreApplication::instance()) {
        session->moveToThread(application->thread());
    }
    return session;
}

void ScreenCastSession::close() {
    setClosedHandler(nullptr);
    if (!handle_.path().isEmpty()) {
        client_.bus().disconnect(QLatin1String(kService), handle_.path(), kSessionInterface,
                                 QStringLiteral("Closed"), this, SLOT(onClosed(QVariantMap)));
        client_.bus().send(QDBusMessage::createMethodCall(
            QLatin1String(kService), handle_.path(), kSessionInterface, QStringLiteral("Close")));
        handle_ = QDBusObjectPath();
    }
}

void ScreenCastSession::setClosedHandler(std::function<void()> handler) {
    const std::lock_guard lock(mutex_);
    closedHandler_ = std::move(handler);
}

void ScreenCastSession::onClosed(const QVariantMap&) {
    logInfo("capture.portal", "the screen cast session was closed by the desktop");
    const std::lock_guard lock(mutex_);
    if (closedHandler_) {
        closedHandler_();
    }
}

Result<ScreenCastStream> ScreenCastSession::open(uint sourceTypes, bool includeCursor,
                                                 std::stop_token stop) {
    const QString interface = QLatin1String(kScreenCast);
    const auto created =
        client_.request(interface, QStringLiteral("CreateSession"), {},
                        {{QStringLiteral("session_handle_token"), PortalClient::newToken()}}, stop,
                        kProtocolTimeout);
    if (!created) {
        return created.error();
    }
    // The specification declares "o", but every implementation sends "s".
    const QVariant handle = created->value(QStringLiteral("session_handle"));
    handle_ = handle.canConvert<QDBusObjectPath>() && handle.userType() != QMetaType::QString
                  ? handle.value<QDBusObjectPath>()
                  : QDBusObjectPath(handle.toString());
    if (handle_.path().isEmpty()) {
        return Error(ErrorCode::PortalUnavailable, "the portal returned no session handle");
    }
    client_.bus().connect(QLatin1String(kService), handle_.path(), kSessionInterface,
                          QStringLiteral("Closed"), this, SLOT(onClosed(QVariantMap)));

    QVariantMap options{{QStringLiteral("types"), sourceTypes},
                        {QStringLiteral("multiple"), false}};
    const uint wanted = includeCursor ? kCursorEmbedded : kCursorHidden;
    if ((client_.property(interface, QStringLiteral("AvailableCursorModes")).toUInt() & wanted) !=
        0) {
        options.insert(QStringLiteral("cursor_mode"), wanted);
    }
    const auto selected =
        client_.request(interface, QStringLiteral("SelectSources"), {QVariant::fromValue(handle_)},
                        options, stop, kProtocolTimeout);
    if (!selected) {
        return selected.error();
    }
    const auto started =
        client_.request(interface, QStringLiteral("Start"),
                        {QVariant::fromValue(handle_), QString()}, {}, stop, kInteractiveTimeout);
    if (!started) {
        return started.error();
    }
    const auto stream = firstStream(started->value(QStringLiteral("streams")));
    if (!stream) {
        return Error(ErrorCode::SourceUnavailable, "the portal returned no stream");
    }
    logInfo("capture.portal", "screen cast session started",
            {{"node", std::to_string(stream->nodeId)}});
    return *stream;
}

Result<UniqueFd> ScreenCastSession::openPipeWireRemote() {
    auto message = QDBusMessage::createMethodCall(QLatin1String(kService), QLatin1String(kPath),
                                                  QLatin1String(kScreenCast),
                                                  QStringLiteral("OpenPipeWireRemote"));
    message << QVariant::fromValue(handle_) << QVariantMap();
    const QDBusReply<QDBusUnixFileDescriptor> reply = client_.bus().call(message);
    if (!reply.isValid() || !reply.value().isValid()) {
        return Error(ErrorCode::PipeWireUnavailable,
                     "OpenPipeWireRemote failed: " + reply.error().message().toStdString());
    }
    // QDBusUnixFileDescriptor closes its copy, so duplicate it.
    UniqueFd fd(::fcntl(reply.value().fileDescriptor(), F_DUPFD_CLOEXEC, 0));
    if (!fd.valid()) {
        return Error(ErrorCode::Internal, "cannot duplicate the PipeWire descriptor");
    }
    return fd;
}

} // namespace lcs::portal
