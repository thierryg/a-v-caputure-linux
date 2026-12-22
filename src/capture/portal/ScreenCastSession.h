// SPDX-License-Identifier: MIT
/// \file ScreenCastSession.h
/// \brief Life cycle of one org.freedesktop.portal.ScreenCast session.
#pragma once

#include "capture/portal/PortalClient.h"
#include "domain/Geometry.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>

namespace lcs::portal {

enum SourceType : uint { kSourceMonitor = 1, kSourceWindow = 2 };
enum CursorMode : uint { kCursorHidden = 1, kCursorEmbedded = 2 };

struct ScreenCastStream {
    std::uint32_t nodeId = 0;
    std::optional<Point> position; ///< Logical position; monitors only.
    std::optional<Size> size;      ///< Logical size.
};

/// One portal session. Create it through makeScreenCastSession(), whose deleter closes
/// the session immediately (removing the sharing indicator) from any thread.
class ScreenCastSession : public QObject {
    Q_OBJECT
public:
    explicit ScreenCastSession(PortalClient client) : client_(std::move(client)) {}

    /// Ends the session. Thread-safe and idempotent; no handler runs afterwards.
    void close();

    /// Runs CreateSession, SelectSources, and Start.
    [[nodiscard]] Result<ScreenCastStream> open(uint sourceTypes, bool includeCursor,
                                                std::stop_token stop);
    /// \return the descriptor of a PipeWire connection restricted to this session.
    [[nodiscard]] Result<UniqueFd> openPipeWireRemote();

    /// \p handler runs on the GUI thread when the user or compositor ends the session.
    void setClosedHandler(std::function<void()> handler);

public slots:
    void onClosed(const QVariantMap& details);

private:
    PortalClient client_;
    QDBusObjectPath handle_;
    std::mutex mutex_;
    std::function<void()> closedHandler_;
};

struct ScreenCastSessionDeleter {
    void operator()(ScreenCastSession* session) const {
        session->close();
        session->deleteLater(); // The object lives on the GUI thread; see the factory.
    }
};
using ScreenCastSessionPtr = std::unique_ptr<ScreenCastSession, ScreenCastSessionDeleter>;

/// Sessions are opened on short-lived workers without an event loop, but the Closed
/// signal needs one, so the object is attached to the application's main thread.
[[nodiscard]] ScreenCastSessionPtr makeScreenCastSession(const PortalClient& client);

} // namespace lcs::portal
