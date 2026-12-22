// SPDX-License-Identifier: MIT
/// \file PortalClient.h
/// \brief Synchronous client of org.freedesktop.portal.* for worker threads.
#pragma once

#include "core/Handle.h"
#include "core/Result.h"

#include <QDBusConnection>
#include <QDBusObjectPath>
#include <QObject>
#include <QString>
#include <QVariantMap>
#include <chrono>
#include <optional>
#include <stop_token>

namespace lcs::portal {

inline constexpr char kService[] = "org.freedesktop.portal.Desktop";
inline constexpr char kPath[] = "/org/freedesktop/portal/desktop";
inline constexpr char kScreenCast[] = "org.freedesktop.portal.ScreenCast";
inline constexpr char kScreenshot[] = "org.freedesktop.portal.Screenshot";
inline constexpr char kGlobalShortcuts[] = "org.freedesktop.portal.GlobalShortcuts";

/// Interactive dialogs may legitimately stay open for minutes.
inline constexpr std::chrono::minutes kInteractiveTimeout{10};
inline constexpr std::chrono::seconds kProtocolTimeout{25};

/// Receives the Response signal of one org.freedesktop.portal.Request object.
class ResponseReceiver : public QObject {
    Q_OBJECT
public:
    [[nodiscard]] bool answered() const { return response_.has_value(); }
    [[nodiscard]] uint response() const { return response_.value_or(2); }
    [[nodiscard]] const QVariantMap& results() const { return results_; }
signals:
    void finished();
public slots:
    void onResponse(uint response, const QVariantMap& results) {
        response_ = response;
        results_ = results;
        emit finished();
    }

private:
    std::optional<uint> response_;
    QVariantMap results_;
};

/// Implements the Request/Response handshake described by the portal specification.
class PortalClient {
public:
    explicit PortalClient(QDBusConnection bus = QDBusConnection::sessionBus());

    /// \return the interface version, or 0 when the interface is absent.
    [[nodiscard]] uint version(const QString& interface) const;
    [[nodiscard]] QVariant property(const QString& interface, const QString& name) const;

    /// Calls \p method and waits for the matching Response signal.
    /// \param arguments positional arguments before the options dictionary.
    /// The caller's thread must not be the GUI thread.
    [[nodiscard]] Result<QVariantMap> request(const QString& interface, const QString& method,
                                              QVariantList arguments, QVariantMap options,
                                              std::stop_token stop,
                                              std::chrono::milliseconds timeout);

    /// \return a unique token usable as handle_token or session_handle_token.
    [[nodiscard]] static QString newToken();
    [[nodiscard]] QDBusConnection& bus() { return bus_; }

private:
    QDBusConnection bus_;
};

} // namespace lcs::portal
