// SPDX-License-Identifier: MIT
/// \file TrayController.h
/// \brief Optional system tray icon.
#pragma once

#include "gui/AppController.h"

#include <QMenu>
#include <QSystemTrayIcon>

namespace lcs::gui {

/// Desktops without a tray (stock GNOME, for example) are supported: active()
/// stays false and the application keeps its regular window.
class TrayController : public QObject {
    Q_OBJECT
public:
    explicit TrayController(AppController& controller);

    void setEnabled(bool enabled);
    [[nodiscard]] bool active() const;

signals:
    void quitRequested();

private:
    void buildMenu();
    void onState(RecordingState state);

    AppController& controller_;
    QMenu menu_;
    QSystemTrayIcon icon_;
    QAction* record_ = nullptr;
    QAction* pause_ = nullptr;
};

} // namespace lcs::gui
