// SPDX-License-Identifier: MIT
/// \file CapturePanel.h
/// \brief Small window of the Print key: image or video, what to capture, and the sound.
#pragma once

#include "gui/AudioSelector.h"

#include <QWidget>

class QGridLayout;
class QPushButton;
class QToolButton;

namespace lcs::gui {

/// The start button, Enter, or a double click on a target starts the capture. While a recording
/// runs, the panel offers to pause or stop it instead. The chosen sound sources are remembered in
/// the settings.
class CapturePanel : public QWidget {
    Q_OBJECT
public:
    explicit CapturePanel(AppController& controller);

    /// Shows the panel on the monitor of the mouse pointer.
    void present();

signals:
    /// Closed without a choice.
    void cancelled();
    void settingsRequested();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void closeEvent(QCloseEvent* event) override;

private:
    void buildChoice(QGridLayout& layout);
    void buildRecording(QGridLayout& layout);
    void setMode(CaptureMode mode);
    void start();

    AppController& controller_;
    CaptureMode mode_;
    bool audioListed_ = false;
    bool finished_ = false;
    std::string monitor_; ///< Where the panel is shown.
    std::map<TargetKind, QToolButton*> targets_;
    QPushButton* start_ = nullptr;
    QToolButton* image_ = nullptr;
    QToolButton* video_ = nullptr;
    QWidget* audioBox_ = nullptr;
    std::unique_ptr<AudioSelector> audio_;
};

} // namespace lcs::gui
