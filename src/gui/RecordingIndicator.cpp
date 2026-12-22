// SPDX-License-Identifier: MIT
#include "gui/RecordingIndicator.h"

#include "gui/Icons.h"
#include "gui/Text.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QScreen>
#include <QTime>
#include <QToolButton>
#include <QWindow>

namespace lcs::gui {
namespace {

constexpr Qt::WindowFlags kOverlayFlags =
    Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::WindowDoesNotAcceptFocus;
constexpr int kDot = 14;
constexpr int kMargin = 12;

} // namespace

RecordingIndicator::RecordingIndicator(AppController& controller)
    : QWidget(nullptr, kOverlayFlags), controller_(controller), time_(new QLabel(this)),
      pause_(new QToolButton(this)), stop_(new QToolButton(this)) {
    setAttribute(Qt::WA_ShowWithoutActivating);
    setObjectName(QStringLiteral("recordingIndicator"));
    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(kMargin * 2 + kDot, 6, kMargin, 6);
    layout->addWidget(time_);
    layout->addWidget(pause_);
    layout->addWidget(stop_);
    pause_->setAutoRaise(true);
    stop_->setAutoRaise(true);
    stop_->setIcon(icon(Glyph::Stop));
    stop_->setToolTip(tr("Stop recording"));
    connect(pause_, &QToolButton::clicked, &controller_,
            [this] { controller_.performAction(QStringLiteral("record-pause")); });
    connect(stop_, &QToolButton::clicked, &controller_, &AppController::stopRecording);
    connect(&controller_, &AppController::recordingStateChanged, this,
            &RecordingIndicator::onState);
    connect(&controller_, &AppController::recordingProgress, this, &RecordingIndicator::refresh);
}

void RecordingIndicator::onState(RecordingState state) {
    state_ = state;
    if (state == RecordingState::Idle) {
        hide();
        moved_ = false;
        return;
    }
    const bool paused = state == RecordingState::Paused;
    pause_->setIcon(icon(paused ? Glyph::Record : Glyph::Pause));
    pause_->setToolTip(paused ? tr("Resume recording") : tr("Pause recording"));
    refresh();
    if (!isVisible()) {
        show();
        place();
    }
    update();
}

void RecordingIndicator::refresh() {
    const auto status = controller_.recordingStatus();
    time_->setText(QStringLiteral("%1  %2").arg(
        Text::of(state_), QTime(0, 0)
                              .addMSecs(static_cast<int>(status.duration.count()))
                              .toString(QStringLiteral("HH:mm:ss"))));
    place();
}

void RecordingIndicator::place() {
    adjustSize();
    if (!moved_) { // The width follows the text, so the corner is computed again.
        const QRect area = screen()->availableGeometry();
        move(area.right() - width() - kMargin, area.bottom() - height() - kMargin);
    }
}

void RecordingIndicator::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.fillRect(rect(), palette().window());
    painter.setPen(palette().color(QPalette::Mid));
    painter.drawRect(rect().adjusted(0, 0, -1, -1));
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(state_ == RecordingState::Recording ? QColor(0xd9, 0x30, 0x25)
                                                         : QColor(0xf9, 0xab, 0x00));
    painter.drawEllipse(kMargin, (height() - kDot) / 2, kDot, kDot);
}

void RecordingIndicator::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton && windowHandle()) {
        moved_ = true;
        windowHandle()->startSystemMove(); // Works on X11 and on Wayland.
    }
}

CountdownWindow::CountdownWindow(AppController& controller) : QWidget(nullptr, kOverlayFlags) {
    setAttribute(Qt::WA_ShowWithoutActivating);
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_TransparentForMouseEvents);
    constexpr int kSide = 200;
    resize(kSide, kSide);
    connect(&controller, &AppController::countdown, this, [this](int seconds) {
        seconds_ = seconds;
        if (seconds <= 0) {
            hide();
            return;
        }
        if (!isVisible()) {
            move(screen()->geometry().center() - rect().center());
            show();
        }
        update();
    });
}

void CountdownWindow::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(0, 0, 0, 170));
    painter.drawEllipse(rect());
    QFont font = painter.font();
    font.setPixelSize(height() / 2);
    font.setBold(true);
    painter.setFont(font);
    painter.setPen(Qt::white);
    painter.drawText(rect(), Qt::AlignCenter, QString::number(seconds_));
}

} // namespace lcs::gui
