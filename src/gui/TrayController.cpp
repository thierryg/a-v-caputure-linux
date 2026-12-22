// SPDX-License-Identifier: MIT
#include "gui/TrayController.h"

#include "core/Logger.h"
#include "core/ProjectInfo.h"
#include "gui/Icons.h"
#include "gui/Pages.h"
#include "gui/Text.h"

namespace lcs::gui {

TrayController::TrayController(AppController& controller) : controller_(controller) {
    buildMenu();
    icon_.setContextMenu(&menu_);
    onState(RecordingState::Idle);
    connect(&icon_, &QSystemTrayIcon::activated, this,
            [this](QSystemTrayIcon::ActivationReason reason) {
                if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick) {
                    controller_.performAction(QStringLiteral("show"));
                }
            });
    connect(&controller_, &AppController::recordingStateChanged, this, &TrayController::onState);
}

void TrayController::buildMenu() {
    const auto add = [this](const QIcon& actionIcon, const QString& text, const char* action) {
        return menu_.addAction(actionIcon, text, &controller_, [this, action] {
            controller_.performAction(QLatin1String(action));
        });
    };
    add(targetIcon(TargetKind::Desktop), tr("Capture the desktop"), "capture-desktop")
        ->setEnabled(controller_.capabilities().supports(Feature::ImageDesktop));
    add(targetIcon(TargetKind::Region), tr("Capture a region"), "capture-region")
        ->setEnabled(controller_.capabilities().supports(Feature::ImageRegion));
    add(targetIcon(TargetKind::Window), tr("Capture a window"), "capture-window")
        ->setEnabled(controller_.capabilities().supports(Feature::ImageWindow));
    menu_.addSeparator();
    record_ = add(icon(Glyph::Record), tr("Start recording"), "record-toggle");
    pause_ = add(icon(Glyph::Pause), tr("Pause"), "record-pause");
    menu_.addSeparator();
    add(icon(Glyph::Video), tr("Open the main window"), "show");
    add(icon(Glyph::Settings), tr("Settings"), "settings");
    menu_.addAction(icon(Glyph::About), tr("About…"), this, [] { AboutDialog::present(nullptr); });
    menu_.addSeparator();
    menu_.addAction(tr("Quit"), this, &TrayController::quitRequested);
}

void TrayController::onState(RecordingState state) {
    const bool idle = state == RecordingState::Idle;
    record_->setText(idle ? tr("Start recording") : tr("Stop recording"));
    record_->setIcon(icon(idle ? Glyph::Record : Glyph::Stop));
    pause_->setText(state == RecordingState::Paused ? tr("Resume") : tr("Pause"));
    pause_->setEnabled(state == RecordingState::Recording || state == RecordingState::Paused);
    icon_.setIcon(trayIcon(state));
    icon_.setToolTip(QStringLiteral("%1 — %2").arg(QLatin1String(project::kName), Text::of(state)));
}

void TrayController::setEnabled(bool enabled) {
    if (enabled && !QSystemTrayIcon::isSystemTrayAvailable()) {
        // The tray host may start after us during login; Qt shows the icon once it appears.
        logWarning("gui.tray", "no system tray is available yet");
    }
    icon_.setVisible(enabled);
}

bool TrayController::active() const {
    return icon_.isVisible() && QSystemTrayIcon::isSystemTrayAvailable();
}

} // namespace lcs::gui
