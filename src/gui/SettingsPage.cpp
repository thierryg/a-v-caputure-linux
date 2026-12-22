// SPDX-License-Identifier: MIT
#include "gui/SettingsPage.h"

#include "core/Logger.h"
#include "desktop/Autostart.h"
#include "encoding/image/ImageEncoder.h"
#include "encoding/video/GpuDetector.h"
#include "gui/Forms.h"

#include <QDialogButtonBox>
#include <QFileDialog>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QTabBar>
#include <QTabWidget>
#include <QThread>
#include <QVBoxLayout>

namespace lcs::gui {

std::vector<std::pair<QString, QString>> availableLanguages() {
    return {{QStringLiteral("en"), QStringLiteral("English")},
            {QStringLiteral("fr"), QStringLiteral("Français")},
            {QStringLiteral("es"), QStringLiteral("Español")},
            {QStringLiteral("de"), QStringLiteral("Deutsch")},
            {QStringLiteral("nl"), QStringLiteral("Nederlands")},
            {QStringLiteral("pt"), QStringLiteral("Português")},
            {QStringLiteral("it"), QStringLiteral("Italiano")}};
}

SettingsPage::SettingsPage(AppController& controller, QWidget* parent)
    : QWidget(parent), controller_(controller), tabs_(new QTabWidget(this)) {
    auto* layout = new QVBoxLayout(this);
    layout->addWidget(tabs_);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Apply | QDialogButtonBox::Reset |
                                             QDialogButtonBox::RestoreDefaults,
                                         this);
    buttons->button(QDialogButtonBox::Apply)->setText(tr("Apply"));
    buttons->button(QDialogButtonBox::Apply)->setObjectName(QStringLiteral("applySettings"));
    buttons->button(QDialogButtonBox::Reset)->setText(tr("Discard changes"));
    buttons->button(QDialogButtonBox::RestoreDefaults)->setText(tr("Restore defaults"));
    connect(buttons->button(QDialogButtonBox::Apply), &QPushButton::clicked, this,
            &SettingsPage::apply);
    connect(buttons->button(QDialogButtonBox::Reset), &QPushButton::clicked, this,
            &SettingsPage::reload);
    connect(buttons->button(QDialogButtonBox::RestoreDefaults), &QPushButton::clicked, this,
            &SettingsPage::restoreDefaults);
    layout->addWidget(buttons);
    // Other pages and the capture panel change settings too; never discard unsaved edits.
    connect(&controller_, &AppController::settingsChanged, this, [this] {
        if (JsonSettingsStore::toJson(working_, {}) == JsonSettingsStore::toJson(saved_, {})) {
            reload();
        }
    });
    reload();
}

void SettingsPage::reload() {
    working_ = controller_.settings();
    saved_ = working_;
    startAtLogin_ = Autostart::isEnabled();
    build();
}

void SettingsPage::restoreDefaults() {
    working_ = Settings{};
    startAtLogin_ = false;
    build();
}

void SettingsPage::apply() {
    if (const Status valid = validateFilenamePattern(working_.general.filenamePattern); !valid) {
        QMessageBox::warning(this, tr("Invalid setting"),
                             tr("The file name pattern is empty or uses an unknown placeholder."));
        return;
    }
    // The login entry shows a tray icon, so it implies the tray.
    working_.general.trayEnabled = working_.general.trayEnabled || startAtLogin_;
    if (const Status status = Autostart::setEnabled(startAtLogin_); !status) {
        logError("gui.settings", status.error());
        QMessageBox::warning(this, tr("Settings"), Text::explain(status.error()));
    }
    controller_.updateSettings(working_);
    saved_ = working_;
}

QFormLayout* SettingsPage::addTab(const QString& title) {
    auto* scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto* content = new QWidget;
    auto* form = new QFormLayout(content);
    form->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);
    scroll->setWidget(content);
    tabs_->addTab(scroll, title);
    return form;
}

void SettingsPage::build() {
    const int current = std::max(0, tabs_->currentIndex());
    while (tabs_->count() > 0) {
        QWidget* page = tabs_->widget(0);
        tabs_->removeTab(0);
        page->deleteLater();
    }
    buildGeneral();
    buildImage();
    buildVideo();
    buildAudio();
    buildCapture();
    buildShortcuts();
    buildPerformance();
    buildStorage();
    buildDiagnostics();
    tabs_->setCurrentIndex(current);
    // Every tab stays in sight; very large fonts still get scroll buttons.
    constexpr int kWidest = 900;
    tabs_->setMinimumWidth(std::min(kWidest, tabs_->tabBar()->sizeHint().width() + 8));
}

void SettingsPage::buildGeneral() {
    auto& g = working_.general;
    auto* form = addTab(tr("General"));
    auto* language = new QComboBox;
    language->setObjectName(QStringLiteral("language"));
    language->addItem(tr("Follow the system"), QString());
    for (const auto& [code, name] : availableLanguages()) {
        language->addItem(name, code);
    }
    language->setCurrentIndex(std::max(0, language->findData(QString::fromStdString(g.language))));
    connect(language, &QComboBox::currentIndexChanged, this,
            [language, &g] { g.language = language->currentData().toString().toStdString(); });
    form->addRow(tr("Language:"), language);
    addEnum(*form, "theme", tr("Theme:"), g.theme);
    addEnum(*form, "defaultMode", tr("Start page:"), g.defaultMode);
    addText(*form, "filenamePattern", tr("File name pattern:"), g.filenamePattern);
    auto* hint = new QLabel(tr("Placeholders: {date} {time} {ms} {target} {app} {n}"));
    form->addRow(QString(), hint);
    addCheck(*form, "confirmOverwrite", tr("Ask before overwriting a file"), g.confirmOverwrite);
    addCheck(*form, "notifications", tr("Show desktop notifications"), g.notifications);
    addCheck(*form, "trayEnabled", tr("Show an icon in the system tray"), g.trayEnabled);
    addCheck(*form, "startAtLogin", tr("Start in the system tray when the session opens"),
             startAtLogin_);
}

void SettingsPage::buildImage() {
    auto& e = working_.image.encoding;
    auto* form = addTab(tr("Image"));
    addEnum<ImageFormat>(*form, "imageFormat", tr("Default format:"), e.format, {},
                         [](ImageFormat f) { return isAvailable(f); });
    addSpin(*form, "pngCompression", tr("PNG compression:"), e.pngCompression, 0, 9);
    addEnum(*form, "pngStrategy", tr("PNG strategy:"), e.pngStrategy);
    addSpin(*form, "jpegQuality", tr("JPEG quality:"), e.jpegQuality, 1, 100);
    addEnum(*form, "jpegSubsampling", tr("JPEG chroma subsampling:"), e.jpegSubsampling);
    addCheck(*form, "jpegProgressive", tr("Progressive JPEG"), e.jpegProgressive);
    if (isAvailable(ImageFormat::WebP)) {
        addSpin(*form, "webpQuality", tr("WebP quality:"), e.webpQuality, 0, 100);
        addSpin(*form, "webpEffort", tr("WebP effort:"), e.webpEffort, 0, 6);
        addCheck(*form, "webpLossless", tr("Lossless WebP"), e.webpLossless);
    }
    addEnum(*form, "tiffCompression", tr("TIFF compression:"), e.tiffCompression);
    if (isAvailable(ImageFormat::Avif)) {
        addSpin(*form, "avifQuality", tr("AVIF quality:"), e.avifQuality, 0, 100);
        addSpin(*form, "avifSpeed", tr("AVIF speed:"), e.avifSpeed, 0, 10);
    }
    addCheck(*form, "embedMetadata", tr("Embed software name and creation date"), e.embedMetadata);
    addCheck(*form, "copyToClipboard", tr("Copy captures to the clipboard"),
             working_.image.copyToClipboard);
    addEnum(*form, "postAction", tr("After a capture:"), working_.image.postAction);
}

void SettingsPage::buildVideo() {
    auto& e = working_.video.encoding;
    auto* form = addTab(tr("Video"));
    // Changing the container or a codec may invalidate the other choice; rebuild to refilter.
    const ChangeHandler refilter = [this] {
        working_.sanitize();
        QMetaObject::invokeMethod(this, &SettingsPage::build, Qt::QueuedConnection);
    };
    addEnum(*form, "container", tr("File format:"), e.container, refilter);
    addEnum<VideoCodec>(*form, "videoCodec", tr("Video codec:"), e.videoCodec, {},
                        [&e](VideoCodec c) { return isCompatible(e.container, c); });
    addEnum(*form, "hardware", tr("Hardware acceleration:"), e.hardware);
    auto* gpu = new QComboBox;
    gpu->setObjectName(QStringLiteral("gpu"));
    gpu->addItem(tr("Automatic"), QString());
    for (const auto& device : detectGraphics().gpus) {
        gpu->addItem(QString::fromStdString(device.name), QString::fromStdString(device.id));
    }
    if (gpu->findData(QString::fromStdString(e.gpu)) < 0) { // Keeps an absent external GPU.
        gpu->addItem(QString::fromStdString(e.gpu), QString::fromStdString(e.gpu));
    }
    gpu->setCurrentIndex(gpu->findData(QString::fromStdString(e.gpu)));
    connect(gpu, &QComboBox::currentIndexChanged, this,
            [gpu, &e] { e.gpu = gpu->currentData().toString().toStdString(); });
    form->addRow(tr("Graphics processor:"), gpu);
    addSpin(*form, "framesPerSecond", tr("Frame rate:"), e.framesPerSecond, 1, 240, tr(" fps"));
    addSpin(*form, "videoWidth", tr("Output width:"), e.width, 0, 16384, tr(" px"),
            tr("Same as source"));
    addSpin(*form, "videoHeight", tr("Output height:"), e.height, 0, 16384, tr(" px"),
            tr("Same as source"));
    addEnum(*form, "rateControl", tr("Rate control:"), e.rateControl);
    addSpin(*form, "videoQuality", tr("Quality (lower is better):"), e.quality, 0, 63);
    addSpin(*form, "videoBitrate", tr("Bitrate:"), e.videoBitrateKbps, 100, 500000, tr(" kbit/s"));
    auto* preset = new QComboBox;
    preset->setObjectName(QStringLiteral("preset"));
    for (const char* name : {"ultrafast", "superfast", "veryfast", "faster", "fast", "medium",
                             "slow", "slower", "veryslow"}) {
        preset->addItem(QLatin1String(name));
    }
    preset->setCurrentText(QString::fromStdString(e.preset));
    connect(preset, &QComboBox::currentTextChanged, this,
            [&e](const QString& text) { e.preset = text.toStdString(); });
    form->addRow(tr("Encoder preset:"), preset);
    addText(*form, "profile", tr("Encoder profile:"), e.profile, tr("Automatic"));
    addEnum(*form, "pixelFormat", tr("Chroma subsampling:"), e.pixelFormat);
    addEnum(*form, "colorSpace", tr("Color space:"), e.colorSpace);
    addEnum(*form, "colorRange", tr("Color range:"), e.colorRange);
    addSpin(*form, "gopSize", tr("Keyframe interval:"), e.gopSize, 0, 6000, tr(" frames"),
            tr("Automatic"));
    addCheck(*form, "fastStart", tr("Optimize MP4 and MOV files for streaming"), e.fastStart);
    addSpin(*form, "stopAfterSeconds", tr("Stop automatically after:"),
            working_.video.stopAfterSeconds, 0, 86400, tr(" s"), tr("Never"));
    addSpin(*form, "stopAfterMegabytes", tr("Stop automatically at size:"),
            working_.video.stopAfterMegabytes, 0, 10'000'000, tr(" MiB"), tr("Never"));
}

void SettingsPage::buildAudio() {
    auto& v = working_.video;
    auto* form = addTab(tr("Audio"));
    addEnum(*form, "audioServer", tr("Audio backend (after a restart):"),
            working_.capture.audioServer);
    addCheck(*form, "recordSystemAudio", tr("Record system audio"), v.recordSystemAudio);
    addCheck(*form, "recordMicrophone", tr("Record the microphone"), v.recordMicrophone);
    addSpin(*form, "systemGain", tr("System volume:"), v.systemGainPercent, 0, 400, tr(" %"));
    addSpin(*form, "microphoneGain", tr("Microphone volume:"), v.microphoneGainPercent, 0, 400,
            tr(" %"));
    addEnum<AudioCodec>(*form, "audioCodec", tr("Audio codec:"), v.encoding.audioCodec, {},
                        [&v](AudioCodec c) { return isCompatible(v.encoding.container, c); });
    addSpin(*form, "audioBitrate", tr("Audio bitrate:"), v.encoding.audioBitrateKbps, 16, 1024,
            tr(" kbit/s"));
    auto* rate = new QComboBox;
    rate->setObjectName(QStringLiteral("audioSampleRate"));
    for (const int hz : {44100, 48000, 96000}) {
        rate->addItem(tr("%1 Hz").arg(hz), hz);
    }
    rate->setCurrentIndex(std::max(0, rate->findData(v.encoding.audioSampleRate)));
    connect(rate, &QComboBox::currentIndexChanged, this,
            [rate, &v] { v.encoding.audioSampleRate = rate->currentData().toInt(); });
    form->addRow(tr("Sample rate:"), rate);
    auto* channels = new QComboBox;
    channels->setObjectName(QStringLiteral("audioChannels"));
    channels->addItem(tr("Mono"), 1);
    channels->addItem(tr("Stereo"), 2);
    channels->setCurrentIndex(channels->findData(v.encoding.audioChannels));
    connect(channels, &QComboBox::currentIndexChanged, this,
            [channels, &v] { v.encoding.audioChannels = channels->currentData().toInt(); });
    form->addRow(tr("Channels:"), channels);
    addSpin(*form, "audioOffset", tr("Audio delay (negative = earlier):"), v.audioOffsetMs, -2000,
            2000, tr(" ms"));
}

void SettingsPage::buildCapture() {
    auto& c = working_.capture;
    const auto capabilities = controller_.capabilities();
    const auto guard = [&capabilities](QWidget* widget, Feature feature) {
        const auto capability = capabilities.of(feature);
        widget->setEnabled(capability.supported);
        widget->setToolTip(Text::of(capability.limitation));
    };
    auto* form = addTab(tr("Capture"));
    addEnum(*form, "backend", tr("Capture backend (after a restart):"), c.backend);
    addEnum(*form, "defaultTarget", tr("Default target:"), c.target);
    auto* monitor = new QComboBox;
    monitor->setObjectName(QStringLiteral("defaultMonitor"));
    monitor->addItem(tr("Primary monitor"), QString());
    for (const auto& m : controller_.monitors()) {
        monitor->addItem(QString::fromStdString(m.name), QString::fromStdString(m.name));
    }
    monitor->setCurrentIndex(std::max(0, monitor->findData(QString::fromStdString(c.monitor))));
    connect(monitor, &QComboBox::currentIndexChanged, this,
            [monitor, &c] { c.monitor = monitor->currentData().toString().toStdString(); });
    form->addRow(tr("Default monitor:"), monitor);
    guard(addCheck(*form, "cursorInImages", tr("Include the cursor in images"), c.cursorInImages),
          Feature::CursorToggle);
    guard(addCheck(*form, "cursorInVideos", tr("Include the cursor in videos"), c.cursorInVideos),
          Feature::CursorToggle);
    guard(addCheck(*form, "highlightClicks", tr("Highlight mouse clicks in videos"),
                   c.highlightClicks),
          Feature::ClickHighlight);
    guard(
        addCheck(*form, "windowDecorations", tr("Include window decorations"), c.windowDecorations),
        Feature::WindowList);
    addCheck(*form, "hideMainWindow", tr("Hide this window during captures"), c.hideMainWindow);
    addSpin(*form, "delaySeconds", tr("Delay before an image:"), c.delaySeconds, 0, 60, tr(" s"),
            tr("None"));
    addSpin(*form, "countdownSeconds", tr("Countdown before a video:"), c.countdownSeconds, 0, 60,
            tr(" s"), tr("None"));
}

void SettingsPage::buildShortcuts() {
    auto& s = working_.shortcuts;
    auto* form = addTab(tr("Shortcuts"));
    auto* info =
        new QLabel(tr("These shortcuts work while the application is running. Shortcuts that "
                      "also start the application are managed by your desktop; the installer "
                      "can register them."));
    info->setWordWrap(true);
    form->addRow(info);
    addCheck(*form, "shortcutsEnabled", tr("Enable global shortcuts"), s.enabled);
    for (auto& [action, sequence] : s.bindings) {
        const QString id = QString::fromStdString(action);
        auto* edit = new QKeySequenceEdit(
            QKeySequence::fromString(QString::fromStdString(sequence), QKeySequence::PortableText));
        edit->setObjectName(QStringLiteral("shortcut-") + id);
        connect(edit, &QKeySequenceEdit::keySequenceChanged, this,
                [&sequence = sequence](const QKeySequence& keys) {
                    sequence = keys.toString(QKeySequence::PortableText).toStdString();
                });
        form->addRow(Text::shortcutAction(id) + QLatin1Char(':'), edit);
        const auto failure = controller_.shortcutFailures().find(id);
        if (failure != controller_.shortcutFailures().end()) {
            auto* warning = new QLabel(QStringLiteral("⚠ ") + failure->second);
            warning->setWordWrap(true);
            form->addRow(QString(), warning);
        }
    }
    if (const QString mechanism = controller_.shortcutMechanism(); !mechanism.isEmpty()) {
        form->addRow(tr("Mechanism:"), new QLabel(mechanism));
    }
}

void SettingsPage::buildPerformance() {
    auto* form = addTab(tr("Performance"));
    addSpin(*form, "encoderThreads",
            tr("Encoder threads (%1 CPU cores):").arg(QThread::idealThreadCount()),
            working_.video.encoding.threads, 0, 256, {}, tr("Automatic"));
    addSpin(*form, "audioBuffer", tr("Audio buffer:"), working_.performance.audioBufferMs, 40, 1000,
            tr(" ms"));
    auto* info = new QLabel(tr("A larger buffer tolerates busy systems better. It does not affect "
                               "synchronization."));
    info->setWordWrap(true);
    form->addRow(QString(), info);
}

void SettingsPage::addDirectory(QFormLayout& form, const char* name, const QString& label,
                                std::string& value, const QString& defaultPath) {
    auto* row = new QWidget;
    auto* layout = new QHBoxLayout(row);
    layout->setContentsMargins({});
    auto* edit = new QLineEdit(QString::fromStdString(value));
    edit->setObjectName(QLatin1String(name));
    edit->setPlaceholderText(defaultPath);
    connect(edit, &QLineEdit::textChanged, this,
            [&value](const QString& text) { value = text.trimmed().toStdString(); });
    auto* browse = new QPushButton(tr("Browse…"));
    connect(browse, &QPushButton::clicked, this, [this, edit, defaultPath] {
        const QString chosen = QFileDialog::getExistingDirectory(
            this, tr("Choose a folder"), edit->text().isEmpty() ? defaultPath : edit->text());
        if (!chosen.isEmpty()) {
            edit->setText(chosen);
        }
    });
    layout->addWidget(edit, 1);
    layout->addWidget(browse);
    form.addRow(label, row);
}

void SettingsPage::buildStorage() {
    auto* form = addTab(tr("Storage"));
    const Settings defaults;
    addDirectory(*form, "imageDirectory", tr("Images folder:"), working_.image.directory,
                 QString::fromStdString(imageDirectory(defaults).string()));
    addDirectory(*form, "videoDirectory", tr("Videos folder:"), working_.video.directory,
                 QString::fromStdString(videoDirectory(defaults).string()));
    addSpin(*form, "minimumFree", tr("Stop when free space falls below:"),
            working_.performance.minimumFreeMegabytes, 16, 1'000'000, tr(" MiB"));
}

void SettingsPage::buildDiagnostics() {
    auto& d = working_.diagnostics;
    auto* form = addTab(tr("Logging"));
    auto* level = new QComboBox;
    level->setObjectName(QStringLiteral("logLevel"));
    for (const char* name : {"ERROR", "WARNING", "INFO", "DEBUG", "TRACE"}) {
        level->addItem(QLatin1String(name));
    }
    level->setCurrentText(QString::fromStdString(d.logLevel));
    connect(level, &QComboBox::currentTextChanged, this,
            [&d](const QString& text) { d.logLevel = text.toStdString(); });
    form->addRow(tr("Log level:"), level);
    addCheck(*form, "logToSyslog", tr("Send messages to the system log (after a restart)"),
             d.logToSyslog);
    addCheck(*form, "logToFile", tr("Write a personal log file (after a restart)"), d.logToFile);
    form->addRow(tr("Log folder:"), new QLabel(stateDirectory()));
}

} // namespace lcs::gui
