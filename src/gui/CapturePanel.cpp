// SPDX-License-Identifier: MIT
#include "gui/CapturePanel.h"

#include "gui/Icons.h"
#include "gui/Text.h"

#include <QButtonGroup>
#include <QCloseEvent>
#include <QComboBox>
#include <QCursor>
#include <QFormLayout>
#include <QGridLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QScreen>
#include <QToolButton>

namespace lcs::gui {
namespace {
constexpr int kMargin = 16;
constexpr int kTargetIcon = 48;
constexpr int kTargetWidth = 130;
constexpr int kButtonHeight = 36;
} // namespace

CapturePanel::CapturePanel(AppController& controller)
    : QWidget(nullptr, Qt::Dialog | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint),
      controller_(controller), mode_(controller.settings().general.defaultMode) {
    setObjectName(QStringLiteral("capturePanel"));
    setWindowTitle(tr("New capture"));
    setWindowIcon(applicationIcon());
    auto* layout = new QGridLayout(this);
    layout->setContentsMargins(kMargin, kMargin, kMargin, kMargin);
    layout->setSpacing(kMargin / 2);
    layout->setSizeConstraint(QLayout::SetFixedSize);
    if (controller.recording()) {
        buildRecording(*layout);
    } else {
        buildChoice(*layout);
    }
}

void CapturePanel::buildChoice(QGridLayout& layout) {
    const QScreen* screen = QGuiApplication::screenAt(QCursor::pos());
    const auto monitors = controller_.monitors();
    for (const auto& monitor : monitors) {
        if (screen && screen->name().toStdString() == monitor.name) {
            monitor_ = monitor.name;
        }
    }

    auto* header = new QHBoxLayout;
    auto* modes = new QButtonGroup(this);
    const auto addMode = [&](Glyph glyph, const QString& text, const char* name, CaptureMode mode) {
        auto* button = new QToolButton(this);
        button->setObjectName(QLatin1String(name));
        button->setIcon(icon(glyph));
        button->setText(text);
        button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        button->setCheckable(true);
        modes->addButton(button);
        header->addWidget(button);
        connect(button, &QToolButton::clicked, this, [this, mode] { setMode(mode); });
        return button;
    };
    image_ = addMode(Glyph::Camera, tr("Image"), "panelImage", CaptureMode::Image);
    video_ = addMode(Glyph::Video, tr("Video"), "panelVideo", CaptureMode::Video);
    header->addStretch(1);
    const auto addSide = [&](const QString& text, const char* name) {
        auto* button = new QToolButton(this);
        button->setObjectName(QLatin1String(name));
        button->setAutoRaise(true);
        button->setToolTip(text);
        button->setAccessibleName(text);
        header->addWidget(button);
        return button;
    };
    auto* settings = addSide(tr("Settings"), "panelSettings");
    settings->setIcon(icon(Glyph::Settings));
    connect(settings, &QToolButton::clicked, this, [this] {
        finished_ = true;
        close();
        emit settingsRequested();
    });
    layout.addLayout(header, 0, 0);

    auto* group = new QButtonGroup(this);
    auto* row = new QHBoxLayout;
    const auto addTarget = [&](TargetKind kind, const QString& text) {
        auto* button = new QToolButton(this);
        button->setObjectName(QStringLiteral("panel-") +
                              QString::fromLatin1(toString(kind).data()));
        button->setIcon(targetIcon(kind));
        button->setIconSize({kTargetIcon, kTargetIcon});
        button->setText(text);
        button->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        button->setMinimumWidth(kTargetWidth);
        button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        row->addWidget(button);
        button->setCheckable(true);
        group->addButton(button);
        targets_[kind] = button;
        button->installEventFilter(this); // A double click starts at once.
    };
    const bool several = monitors.size() > 1;
    addTarget(TargetKind::Desktop, several ? tr("All screens") : tr("Entire screen"));
    // Wayland portals can record a monitor but not the whole desktop.
    if (several || !controller_.capabilities().supports(Feature::VideoDesktop)) {
        addTarget(TargetKind::Monitor, tr("This screen"));
    }
    addTarget(TargetKind::Region, Text::of(TargetKind::Region));
    addTarget(TargetKind::Window, Text::of(TargetKind::Window));
    layout.addLayout(row, 1, 0);

    audioBox_ = new QWidget(this);
    auto* form = new QFormLayout(audioBox_);
    form->setContentsMargins({});
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    audio_ = std::make_unique<AudioSelector>(*form);
    layout.addWidget(audioBox_, 2, 0);

    auto* buttons = new QHBoxLayout;
    auto* cancel = new QPushButton(tr("Cancel"), this);
    cancel->setObjectName(QStringLiteral("panelCancel"));
    connect(cancel, &QPushButton::clicked, this, &QWidget::close);
    start_ = new QPushButton(this);
    start_->setObjectName(QStringLiteral("panelStart"));
    start_->setDefault(true);
    connect(start_, &QPushButton::clicked, this, &CapturePanel::start);
    for (auto* button : {cancel, start_}) {
        button->setMinimumHeight(kButtonHeight);
    }
    buttons->addWidget(cancel, 1);
    buttons->addWidget(start_, 2);
    layout.addLayout(buttons, 3, 0);

    TargetKind preferred = controller_.settings().capture.target;
    if (preferred == TargetKind::ActiveWindow) {
        preferred = TargetKind::Window; // The panel itself is active now.
    }
    const auto found = targets_.find(preferred);
    (found != targets_.end() ? found : targets_.begin())->second->setChecked(true);
    setMode(mode_);
}

void CapturePanel::buildRecording(QGridLayout& layout) {
    layout.addWidget(new QLabel(tr("A recording is running."), this), 0, 0, 1, 3);
    const bool paused = controller_.recordingStatus().state == RecordingState::Paused;
    const auto add = [&](Glyph glyph, const QString& text, const char* name, int column) {
        auto* button = new QPushButton(icon(glyph), text, this);
        button->setObjectName(QLatin1String(name));
        layout.addWidget(button, 1, column);
        return button;
    };
    const auto act = [this](const char* action) {
        finished_ = true;
        close();
        controller_.performAction(QLatin1String(action));
    };
    auto* stop = add(Glyph::Stop, tr("Stop recording"), "panelStop", 0);
    connect(stop, &QPushButton::clicked, this, [act] { act("record-stop"); });
    auto* pause = add(paused ? Glyph::Record : Glyph::Pause, paused ? tr("Resume") : tr("Pause"),
                      "panelPause", 1);
    connect(pause, &QPushButton::clicked, this, [act] { act("record-pause"); });
    auto* cancel = new QPushButton(tr("Close"), this);
    cancel->setObjectName(QStringLiteral("panelCancel"));
    layout.addWidget(cancel, 1, 2);
    connect(cancel, &QPushButton::clicked, this, &QWidget::close);
}

void CapturePanel::setMode(CaptureMode mode) {
    mode_ = mode;
    const bool video = mode == CaptureMode::Video;
    (video ? video_ : image_)->setChecked(true);
    const auto capabilities = controller_.capabilities();
    for (const auto& [kind, button] : targets_) {
        const auto capability = capabilities.of(video ? videoFeature(kind) : imageFeature(kind));
        button->setEnabled(capability.supported);
        button->setToolTip(Text::of(capability.limitation));
    }
    const auto checked = std::find_if(targets_.begin(), targets_.end(),
                                      [](const auto& t) { return t.second->isChecked(); });
    if (checked == targets_.end() || !checked->second->isEnabled()) {
        const auto usable = std::find_if(targets_.begin(), targets_.end(),
                                         [](const auto& t) { return t.second->isEnabled(); });
        if (usable != targets_.end()) {
            usable->second->setChecked(true);
        }
    }
    start_->setEnabled(std::any_of(targets_.begin(), targets_.end(),
                                   [](const auto& t) { return t.second->isEnabled(); }));
    start_->setText(video ? tr("Start recording") : tr("Capture"));
    start_->setIcon(icon(video ? Glyph::Record : Glyph::Camera));
    audioBox_->setVisible(video);
    if (video && !std::exchange(audioListed_, true)) {
        audio_->fill(controller_);
    }
}

void CapturePanel::start() {
    const auto checked = std::find_if(targets_.begin(), targets_.end(),
                                      [](const auto& t) { return t.second->isChecked(); });
    if (checked == targets_.end() || !checked->second->isEnabled()) {
        return;
    }
    const TargetKind kind = checked->first;
    finished_ = true;
    CaptureTarget target;
    target.kind = kind;
    if (kind == TargetKind::Monitor) {
        target.monitor = monitor_;
    }
    close(); // The controller waits for the repaint, so the panel is not in the picture.
    if (mode_ == CaptureMode::Video) {
        Settings settings = controller_.settings();
        audio_->store(settings);
        if (audio_->system->isEnabled() &&
            JsonSettingsStore::toJson(settings, {}) !=
                JsonSettingsStore::toJson(controller_.settings(), {})) {
            controller_.updateSettings(settings);
        }
        CaptureOverrides overrides;
        overrides.applications = audio_->applications();
        controller_.startRecording(target, overrides);
    } else {
        controller_.takeScreenshot(target);
    }
}

void CapturePanel::present() {
    adjustSize();
    const QScreen* screen = QGuiApplication::screenAt(QCursor::pos());
    if (!screen) {
        screen = QGuiApplication::primaryScreen();
    }
    if (screen) {
        move(screen->availableGeometry().center() - rect().center());
    }
    show();
    raise();
    activateWindow();
    if (start_) {
        start_->setFocus(); // Print, then Enter, takes the default target.
    }
}

bool CapturePanel::eventFilter(QObject* watched, QEvent* event) {
    if (event->type() == QEvent::MouseButtonDblClick) {
        start();
        return true;
    }
    return QWidget::eventFilter(watched, event);
}

void CapturePanel::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.fillRect(rect(), palette().window());
    painter.setPen(palette().color(QPalette::Mid));
    painter.drawRect(rect().adjusted(0, 0, -1, -1));
}

void CapturePanel::keyPressEvent(QKeyEvent* event) {
    const bool enter = event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter;
    auto* focused = qobject_cast<QPushButton*>(focusWidget());
    if (event->key() == Qt::Key_Escape) {
        close();
    } else if (enter && focused) {
        focused->click();
    } else if (enter && start_) {
        start_->click();
    } else {
        QWidget::keyPressEvent(event);
    }
}

void CapturePanel::closeEvent(QCloseEvent* event) {
    event->accept();
    if (!std::exchange(finished_, true)) {
        emit cancelled();
    }
}

} // namespace lcs::gui
