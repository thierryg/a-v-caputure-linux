// SPDX-License-Identifier: MIT
/// \file RecordingIndicator.h
/// \brief Small always-on-top bar that is visible for as long as a recording runs.
#pragma once

#include "gui/AppController.h"

#include <QWidget>

class QLabel;
class QToolButton;

namespace lcs::gui {

class RecordingIndicator : public QWidget {
    Q_OBJECT
public:
    explicit RecordingIndicator(AppController& controller);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;

private:
    void onState(RecordingState state);
    void refresh();
    /// Keeps the bar in the corner of the screen until the user moves it.
    void place();

    AppController& controller_;
    RecordingState state_ = RecordingState::Idle;
    bool moved_ = false;
    QLabel* time_;
    QToolButton* pause_;
    QToolButton* stop_;
};

/// Large number shown in the middle of the screen before a capture.
class CountdownWindow : public QWidget {
    Q_OBJECT
public:
    explicit CountdownWindow(AppController& controller);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    int seconds_ = 0;
};

} // namespace lcs::gui
