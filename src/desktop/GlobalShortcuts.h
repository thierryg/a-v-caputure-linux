// SPDX-License-Identifier: MIT
/// \file GlobalShortcuts.h
/// \brief In-process global shortcuts (Strategy: X11 key grabs or the portal).
#pragma once

#include "core/Result.h"

#include <QObject>
#include <QString>
#include <cstdint>
#include <map>
#include <memory>
#include <vector>

namespace lcs {

struct ShortcutBinding {
    QString action;      ///< Identifier understood by SingleInstance::Activate.
    QString description; ///< Shown by the desktop in its own dialogs.
    QString sequence;    ///< QKeySequence portable text, e.g. "Shift+Print".
};

/// Registers system-wide shortcuts while the application is running. Persistent
/// shortcuts are managed by the desktop itself: see scripts/shortcuts.py.
class IGlobalShortcuts : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
    /// Replaces the active bindings. \return action → reason for each one that failed;
    /// a key owned by another client is reported and never stolen.
    virtual std::map<QString, QString>
    setBindings(const std::vector<ShortcutBinding>& bindings) = 0;
    [[nodiscard]] virtual QString mechanism() const = 0;

signals:
    void activated(const QString& action);
};

/// XGrabKey-based registration on its own connection.
[[nodiscard]] Result<std::unique_ptr<IGlobalShortcuts>> createX11Shortcuts();
/// org.freedesktop.portal.GlobalShortcuts; fails when the desktop lacks it.
[[nodiscard]] Result<std::unique_ptr<IGlobalShortcuts>> createPortalShortcuts();

/// X11 keysym and modifier mask for a sequence. Exposed for tests.
struct X11Key {
    std::uint32_t keysym = 0;
    std::uint16_t modifiers = 0;
};
[[nodiscard]] std::optional<X11Key> toX11Key(const QString& sequence);
/// Trigger syntax of the XDG shortcuts specification, e.g. "SHIFT+Print".
[[nodiscard]] QString toPortalTrigger(const QString& sequence);

} // namespace lcs
