// SPDX-License-Identifier: MIT
#include "gui/Forms.h"
#include "gui/Icons.h"
#include "gui/Pages.h"

#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QProgressBar>
#include <QPushButton>
#include <QTime>
#include <QVBoxLayout>

namespace lcs::gui {

VideoPage::VideoPage(AppController& controller, QWidget* parent)
    : QWidget(parent), controller_(controller), draft_(controller.settings()),
      target_(new TargetSelector(controller, CaptureMode::Video, this)),
      options_(new QWidget(this)),
      start_(new QPushButton(icon(Glyph::Record), tr("Start recording"), this)),
      pause_(new QPushButton(icon(Glyph::Pause), tr("Pause"), this)),
      stop_(new QPushButton(icon(Glyph::Stop), tr("Stop"), this)), status_(new QLabel(this)),
      details_(new QLabel(this)), encoder_(new QLabel(this)), level_(new QProgressBar(this)) {
    auto* layout = new QVBoxLayout(this);
    auto* targetBox = new QGroupBox(tr("What to record"), this);
    (new QVBoxLayout(targetBox))->addWidget(target_);

    auto* videoBox = new QGroupBox(tr("Video"), options_);
    auto* form = new QFormLayout(videoBox);
    auto& encoding = draft_.video.encoding;
    const auto save = [this] { persist(); };
    container_ = addEnum(*form, "quickContainer", tr("File format:"), encoding.container, save);
    codec_ = addEnum(*form, "quickVideoCodec", tr("Video codec:"), encoding.videoCodec, save);
    addSpin(*form, "quickFps", tr("Frame rate:"), encoding.framesPerSecond, 1, 240, tr(" fps"), {},
            save);

    auto* audioBox = new QGroupBox(tr("Audio"), options_);
    auto* audioForm = new QFormLayout(audioBox);
    audio_ = std::make_unique<AudioSelector>(*audioForm);

    auto* optionLayout = new QHBoxLayout(options_);
    optionLayout->setContentsMargins({});
    optionLayout->addWidget(videoBox, 1);
    optionLayout->addWidget(audioBox, 1);

    start_->setObjectName(QStringLiteral("startButton"));
    pause_->setObjectName(QStringLiteral("pauseButton"));
    stop_->setObjectName(QStringLiteral("stopButton"));
    auto* buttons = new QHBoxLayout;
    for (auto* button : {start_, pause_, stop_}) {
        button->setMinimumHeight(44);
        buttons->addWidget(button, button == start_ ? 2 : 1);
    }

    auto* statusBox = new QGroupBox(tr("Status"), this);
    auto* statusLayout = new QVBoxLayout(statusBox);
    QFont large = status_->font();
    large.setPointSize(large.pointSize() + 6);
    large.setBold(true);
    status_->setFont(large);
    status_->setObjectName(QStringLiteral("recordingStatus"));
    details_->setWordWrap(true);
    encoder_->setWordWrap(true);
    encoder_->setObjectName(QStringLiteral("encoderLabel"));
    level_->setRange(0, 100);
    level_->setFormat(tr("Audio level"));
    statusLayout->addWidget(status_);
    statusLayout->addWidget(details_);
    statusLayout->addWidget(level_);
    statusLayout->addWidget(encoder_);

    layout->addWidget(targetBox);
    layout->addWidget(options_);
    layout->addLayout(buttons);
    layout->addWidget(statusBox);
    layout->addStretch(1);

    connect(start_, &QPushButton::clicked, this, [this] {
        CaptureOverrides overrides;
        overrides.applications = audio_->applications();
        controller_.startRecording(target_->target(), overrides);
    });
    connect(pause_, &QPushButton::clicked, &controller_,
            [this] { controller_.performAction(QStringLiteral("record-pause")); });
    connect(stop_, &QPushButton::clicked, &controller_, &AppController::stopRecording);
    connect(&controller_, &AppController::recordingStateChanged, this, &VideoPage::onState);
    connect(&controller_, &AppController::recordingProgress, this, &VideoPage::onProgress);
    connect(&controller_, &AppController::hardwareDetected, this, [this] {
        if (!controller_.recording()) {
            showHardware();
        }
    });
    connect(&controller_, &AppController::busyChanged, this, [this](bool busy) {
        start_->setEnabled(!busy);
        options_->setEnabled(!busy);
        target_->setEnabled(!busy);
    });
    audio_->fill(controller_);
    for (auto* combo : {audio_->system, audio_->microphone}) {
        connect(combo, &QComboBox::currentIndexChanged, this, &VideoPage::persist);
    }
    // The capture panel changes the same sources.
    connect(&controller_, &AppController::settingsChanged, this,
            [this] { audio_->show(controller_.settings()); });
    persist();
    onState(RecordingState::Idle);
}

void VideoPage::persist() {
    // Disable codecs that the chosen container cannot store.
    draft_.sanitize();
    const auto& encoding = draft_.video.encoding;
    {
        const QSignalBlocker blocker(codec_);
        codec_->clear();
        for (const auto codec : allValues<VideoCodec>()) {
            if (isCompatible(encoding.container, codec)) {
                codec_->addItem(Text::of(codec), static_cast<int>(codec));
            }
        }
        codec_->setCurrentIndex(codec_->findData(static_cast<int>(encoding.videoCodec)));
    }
    Settings next = controller_.settings();
    next.video.encoding.container = encoding.container;
    next.video.encoding.videoCodec = encoding.videoCodec;
    next.video.encoding.audioCodec = encoding.audioCodec;
    next.video.encoding.audioSampleRate = encoding.audioSampleRate;
    next.video.encoding.framesPerSecond = encoding.framesPerSecond;
    audio_->store(next);
    if (JsonSettingsStore::toJson(next, {}) !=
        JsonSettingsStore::toJson(controller_.settings(), {})) {
        controller_.updateSettings(next);
    }
}

void VideoPage::onState(RecordingState state) {
    const bool running = state == RecordingState::Recording || state == RecordingState::Paused;
    start_->setEnabled(state == RecordingState::Idle && !controller_.busy() &&
                       controller_.backend());
    pause_->setEnabled(running);
    pause_->setText(state == RecordingState::Paused ? tr("Resume") : tr("Pause"));
    pause_->setIcon(icon(state == RecordingState::Paused ? Glyph::Record : Glyph::Pause));
    stop_->setEnabled(running || state == RecordingState::Starting);
    status_->setText(Text::of(state));
    QPalette palette = status_->palette();
    palette.setColor(QPalette::WindowText, state == RecordingState::Recording
                                               ? QColor(0xd9, 0x30, 0x25)
                                               : this->palette().color(QPalette::WindowText));
    status_->setPalette(palette);
    if (state == RecordingState::Idle) {
        details_->setText(
            tr("Videos are saved to %1")
                .arg(QString::fromStdString(videoDirectory(controller_.settings()).string())));
        showHardware();
        level_->setValue(0);
        level_->hide();
    }
}

void VideoPage::showHardware() {
    encoder_->setToolTip({});
    const auto& hardware = controller_.hardware();
    if (!hardware) {
        encoder_->setText(tr("Detecting the graphics hardware…"));
        return;
    }
    QStringList gpus;
    for (const auto& gpu : hardware->graphics.gpus) {
        gpus << QString::fromStdString(gpu.name);
    }
    QStringList codecs;
    for (const auto codec : allValues<VideoCodec>()) {
        if (const auto* encoder = hardware->encoderFor(codec)) {
            codecs << QStringLiteral("%1 (%2)").arg(Text::of(codec), Text::of(encoder->technology));
        }
    }
    encoder_->setText((gpus.isEmpty() ? tr("No graphics processor was found.")
                                      : tr("Graphics: %1").arg(gpus.join(QStringLiteral(", ")))) +
                      QLatin1Char('\n') +
                      (codecs.isEmpty()
                           ? tr("Videos are encoded by the processor.")
                           : tr("Hardware encoding: %1").arg(codecs.join(QStringLiteral(", ")))));
}

void VideoPage::onProgress() {
    const RecordingStatus s = controller_.recordingStatus();
    if (s.state != RecordingState::Recording && s.state != RecordingState::Paused) {
        return;
    }
    constexpr double kMinuteMs = 60000.0;
    const auto ms = static_cast<double>(std::max<std::int64_t>(1, s.duration.count()));
    const auto perMinute = static_cast<qint64>(static_cast<double>(s.bytes) * kMinuteMs / ms);
    const QLocale locale;
    status_->setText(QStringLiteral("%1  %2").arg(
        Text::of(s.state), QTime(0, 0)
                               .addMSecs(static_cast<int>(s.duration.count()))
                               .toString(QStringLiteral("HH:mm:ss"))));
    QString text =
        tr("%1 written, about %2 per minute — %3 fps, %4 frames dropped")
            .arg(locale.formattedDataSize(static_cast<qint64>(s.bytes)),
                 locale.formattedDataSize(perMinute), locale.toString(s.measuredFps, 'f', 1),
                 locale.toString(static_cast<qulonglong>(s.droppedFrames)));
    text += QLatin1Char('\n') + QString::fromStdString(s.destination.string());
    for (const auto& name : s.lostAudioSources) {
        text += QLatin1Char('\n') + tr("Audio source lost: %1").arg(QString::fromStdString(name));
    }
    details_->setText(text);
    level_->setVisible(s.hasAudio);
    level_->setValue(static_cast<int>(s.audioPeak * 100.0F));

    QStringList reasons;
    for (const auto& attempt : s.encoder.attempts) {
        reasons << QStringLiteral("%1: %2").arg(QString::fromStdString(attempt.name),
                                                QString::fromStdString(attempt.reason));
    }
    encoder_->setText(tr("Encoder: %1 (%2)")
                          .arg(QString::fromStdString(s.encoder.name),
                               s.encoder.technology == HardwareMode::SoftwareOnly
                                   ? tr("software")
                                   : tr("hardware, %1").arg(Text::of(s.encoder.technology))));
    encoder_->setToolTip(reasons.join(QLatin1Char('\n')));
}

} // namespace lcs::gui
