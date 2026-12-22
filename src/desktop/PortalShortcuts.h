// SPDX-License-Identifier: MIT
/// \file PortalShortcuts.h
/// \brief Client of org.freedesktop.portal.GlobalShortcuts.
#pragma once

#include "capture/portal/PortalClient.h"
#include "desktop/GlobalShortcuts.h"

#include <thread>
#include <vector>

namespace lcs {

/// The desktop decides on the final key and may show a confirmation dialog.
class PortalShortcuts final : public IGlobalShortcuts {
    Q_OBJECT
public:
    PortalShortcuts();
    ~PortalShortcuts() override;

    std::map<QString, QString> setBindings(const std::vector<ShortcutBinding>& bindings) override;
    QString mechanism() const override {
        return QStringLiteral("XDG Desktop Portal GlobalShortcuts");
    }

private slots:
    void onActivated(const QDBusMessage& message);

private:
    void closeSession();

    portal::PortalClient client_;
    QDBusObjectPath session_; ///< GUI thread only.
    std::jthread worker_;     ///< Runs the blocking portal handshake.
};

} // namespace lcs
