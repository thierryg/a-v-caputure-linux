// SPDX-License-Identifier: MIT
#include "gui/AppController.h"

#include "core/Logger.h"
#include "gui/Text.h"

#include <QClipboard>
#include <QDesktopServices>
#include <QFileInfo>
#include <QGuiApplication>
#include <QUrl>

namespace lcs::gui {
namespace {

constexpr int kProgressIntervalMs = 250;
/// Time for the compositor to repaint without our windows (animations included).
constexpr int kHideDelayMs = 350;

} // namespace

QImage toQImage(const Image& image) {
    const auto format = [&image] {
        switch (image.format()) {
        case PixelFormat::BGRx:
            return QImage::Format_RGB32;
        case PixelFormat::BGRA:
            return QImage::Format_ARGB32;
        case PixelFormat::RGBx:
            return QImage::Format_RGBX8888;
        case PixelFormat::RGBA:
            return QImage::Format_RGBA8888;
        }
        return QImage::Format_RGB32;
    }();
    return QImage(image.data(), image.size().width, image.size().height,
                  static_cast<qsizetype>(image.stride()), format)
        .copy();
}

AppController::AppController(ControllerDependencies dependencies, QObject* parent)
    : QObject(parent), deps_(std::move(dependencies)) {
    if (auto loaded = deps_.store->load()) {
        settings_ = std::move(*loaded);
    } else {
        logError("application", loaded.error());
    }
    if (const Status status = deps_.history->load(); !status) {
        logError("application", status.error());
    }
    progressTimer_.setInterval(kProgressIntervalMs);
    connect(&progressTimer_, &QTimer::timeout, this, &AppController::recordingProgress);
}

AppController::~AppController() {
    shutdown();
}

void AppController::shutdown() {
    shuttingDown_ = true;
    if (session_) {
        session_->stop();
    }
    detector_.request_stop();
    worker_ = {}; // Requests a stop and waits, so that the file is finalized.
    detector_ = {};
}

void AppController::detectHardware() {
    if (!deps_.hardwareDetector || shuttingDown_) {
        return;
    }
    hardware_.reset();
    detector_ = std::jthread([this](const std::stop_token& stop) {
        auto report = deps_.hardwareDetector(stop);
        if (stop.stop_requested()) {
            return;
        }
        QMetaObject::invokeMethod(
            this,
            [this, report = std::move(report)]() mutable {
                hardware_ = std::move(report);
                emit hardwareDetected();
            },
            Qt::QueuedConnection);
    });
}

CapabilityMatrix AppController::capabilities() const {
    return deps_.backend ? deps_.backend->capabilities() : CapabilityMatrix{};
}

std::vector<MonitorInfo> AppController::monitors() const {
    if (deps_.backend) {
        if (auto list = deps_.backend->monitorProvider().monitors()) {
            return std::move(*list);
        }
    }
    return {};
}

std::vector<WindowInfo> AppController::windows() const {
    if (deps_.backend && deps_.backend->windowProvider()) {
        if (auto list = deps_.backend->windowProvider()->windows()) {
            // Our own windows are hidden during a capture.
            std::erase_if(*list, [](const WindowInfo& w) {
                return w.pid == QCoreApplication::applicationPid();
            });
            return std::move(*list);
        }
    }
    return {};
}

RecordingStatus AppController::recordingStatus() const {
    return session_ ? session_->status() : RecordingStatus{};
}

CaptureTarget AppController::defaultTarget() const {
    CaptureTarget target;
    target.kind = settings_.capture.target;
    target.monitor = settings_.capture.monitor;
    return target;
}

void AppController::updateSettings(const Settings& settings) {
    settings_ = settings;
    for (const auto& note : settings_.sanitize()) {
        logWarning("application", "corrected an invalid setting", {{"detail", note}});
    }
    if (const Status status = deps_.store->save(settings_); !status) {
        fail(status.error());
    }
    applyRuntimeSettings();
    emit settingsChanged();
}

void AppController::copyToClipboard(const QImage& image) {
    QGuiApplication::clipboard()->setImage(image);
    emit imageCopied();
}

void AppController::applyRuntimeSettings() {
    Logger::instance().setLevel(
        parseLogLevel(settings_.diagnostics.logLevel).value_or(LogLevel::Info));
    shortcutFailures_.clear();
    if (!settings_.shortcuts.enabled) {
        shortcuts_.reset();
        return;
    }
    if (!shortcuts_) {
        auto created = deps_.environment.session == SessionType::Wayland ? createPortalShortcuts()
                                                                         : createX11Shortcuts();
        if (!created) {
            logError("application", created.error());
            for (const auto& [action, sequence] : settings_.shortcuts.bindings) {
                shortcutFailures_[QString::fromStdString(action)] = Text::explain(created.error());
            }
            return;
        }
        shortcuts_ = std::move(*created);
        connect(shortcuts_.get(), &IGlobalShortcuts::activated, this,
                &AppController::performAction);
    }
    std::vector<ShortcutBinding> bindings;
    for (const auto& [action, sequence] : settings_.shortcuts.bindings) {
        const QString id = QString::fromStdString(action);
        bindings.push_back({id, Text::shortcutAction(id), QString::fromStdString(sequence)});
    }
    shortcutFailures_ = shortcuts_->setBindings(bindings);
    for (const auto& [action, reason] : shortcutFailures_) {
        logWarning("application", "shortcut not registered", {{"action", action.toStdString()}});
    }
}

QString AppController::shortcutMechanism() const {
    return shortcuts_ ? shortcuts_->mechanism() : QString();
}

void AppController::setBusy(bool busy) {
    if (busy_ != busy) {
        busy_ = busy;
        emit busyChanged(busy);
    }
}

void AppController::fail(const Error& error, bool fatal) {
    if (error.code() != ErrorCode::Cancelled) {
        logError("application", error);
    }
    emit failed(error, fatal);
}

bool AppController::ensureSupported(Feature feature) {
    if (!deps_.backend) {
        fail(deps_.backendError.value_or(
            Error(ErrorCode::UnsupportedDisplay, "no capture backend is available")));
        return false;
    }
    if (!deps_.backend->capabilities().supports(feature)) {
        fail(Error(ErrorCode::UnsupportedFeature,
                   std::string(toString(feature)) + " is not supported in this session"));
        return false;
    }
    return true;
}

std::string AppController::applicationClass(const CaptureTarget& target) const {
    if (target.window != 0) {
        for (const auto& window : windows()) {
            if (window.id == target.window) {
                return window.applicationClass;
            }
        }
    }
    return {};
}

template <typename Work, typename Done>
void AppController::runAsync(Work work, Done done) {
    worker_ = std::jthread([this, work = std::move(work),
                            done = std::move(done)](const std::stop_token& stop) mutable {
        auto result = std::make_shared<decltype(work(stop))>(work(stop));
        QMetaObject::invokeMethod(
            this,
            [this, result, done = std::move(done)]() mutable {
                if (!shuttingDown_) {
                    done(std::move(*result));
                }
            },
            Qt::QueuedConnection);
    });
}

void AppController::prepare(int seconds, std::function<void()> next) {
    setBusy(true);
    tick(seconds, std::move(next));
}

void AppController::tick(int seconds, std::function<void()> next) {
    constexpr int kSecondMs = 1000;
    if (shuttingDown_) {
        return;
    }
    emit countdown(seconds);
    if (seconds > 0) {
        QTimer::singleShot(kSecondMs, this,
                           [this, seconds, next = std::move(next)] { tick(seconds - 1, next); });
        return;
    }
    emit captureAboutToStart();
    QTimer::singleShot(kHideDelayMs, this, std::move(next));
}

void AppController::selectInteractively(
    TargetKind kind, std::function<void(CaptureTarget, std::shared_ptr<Image>, Rect)> next) {
    const auto abort = [this](const Error& error) {
        emit captureFinished();
        setBusy(false);
        fail(error);
    };
    // Window rectangles must match the frozen image, so list them together.
    const auto candidates = kind == TargetKind::Window ? windows() : std::vector<WindowInfo>{};
    runAsync(
        [this](const std::stop_token& stop) {
            return ScreenshotService(*deps_.backend).capture({CaptureTarget{}, false, true}, stop);
        },
        [this, kind, candidates, abort, next = std::move(next)](Result<Image> frozen) {
            if (!frozen) {
                abort(frozen.error());
                return;
            }
            const auto bounds = deps_.backend->desktopBounds();
            if (!bounds) {
                abort(bounds.error());
                return;
            }
            auto image = std::make_shared<Image>(std::move(*frozen));
            const Rect pixels{0, 0, image->size().width, image->size().height};
            std::vector<Rect> areas;
            std::vector<std::uint64_t> ids;
            for (const auto& window : candidates) {
                if (!window.minimized && !window.geometry.empty()) {
                    areas.push_back(mapRect(window.geometry, *bounds, pixels));
                    ids.push_back(window.id);
                }
            }
            if (kind == TargetKind::Window && areas.empty()) {
                // Native Wayland protocols list windows but not their positions.
                abort(Error(ErrorCode::SourceUnavailable,
                            "no window position is known; choose a window from the list"));
                return;
            }
            const auto mode =
                kind == TargetKind::Window ? RegionModel::Mode::Pick : RegionModel::Mode::Region;
            selector_ = std::make_unique<RegionSelector>(toQImage(*image), *bounds, monitors(),
                                                         mode, std::move(areas));
            connect(selector_.get(), &RegionSelector::cancelled, this, [this, abort] {
                selector_.release()->deleteLater();
                abort(Error(ErrorCode::Cancelled, "the selection was cancelled"));
            });
            connect(selector_.get(), &RegionSelector::selected, this,
                    [this, kind, ids, image, bounds = *bounds, pixels, next](const Rect& area,
                                                                             int candidate) {
                        selector_.release()->deleteLater();
                        CaptureTarget target;
                        target.kind = kind;
                        target.region = mapRect(area, pixels, bounds);
                        if (candidate >= 0) {
                            target.window = ids.at(static_cast<std::size_t>(candidate));
                        }
                        next(target, image, area);
                    });
            selector_->show();
        });
}

void AppController::takeScreenshot(const CaptureTarget& target, const CaptureOverrides& overrides) {
    if (busy_ || recording()) {
        fail(Error(ErrorCode::InvalidState, "another capture is in progress"));
        return;
    }
    if (!ensureSupported(imageFeature(target.kind))) {
        return;
    }
    const auto capture = [this, overrides](const CaptureTarget& resolved) {
        runAsync(
            [this, request = makeImageRequest(settings_, resolved)](const std::stop_token& stop) {
                return ScreenshotService(*deps_.backend).capture(request, stop);
            },
            [this, resolved, overrides](Result<Image> image) {
                emit captureFinished();
                if (!image) {
                    setBusy(false);
                    fail(image.error());
                    return;
                }
                storeImage(std::make_shared<Image>(std::move(*image)), resolved, overrides);
            });
    };
    const bool region = target.kind == TargetKind::Region && target.region.empty();
    const bool pick = target.kind == TargetKind::Window && target.window == 0 &&
                      capabilities().supports(Feature::WindowList);
    // The active window must be resolved before our own overlay can take the focus.
    prepare(settings_.capture.delaySeconds, [this, target, overrides, capture, region, pick] {
        if (!region && !pick) {
            capture(target);
            return;
        }
        selectInteractively(
            target.kind, [this, overrides, capture, region](const CaptureTarget& chosen,
                                                            const std::shared_ptr<Image>& frozen,
                                                            const Rect& area) {
                if (!region) {
                    // Read the window itself so that overlapping windows do not show.
                    QTimer::singleShot(kHideDelayMs, this, [capture, chosen] { capture(chosen); });
                    return;
                }
                emit captureFinished();
                auto cropped = frozen->cropped(area);
                if (!cropped) {
                    setBusy(false);
                    fail(cropped.error());
                    return;
                }
                storeImage(std::make_shared<Image>(std::move(*cropped)), chosen, overrides);
            });
    });
}

void AppController::storeImage(const std::shared_ptr<Image>& image, const CaptureTarget& target,
                               const CaptureOverrides& overrides) {
    OutputPolicy policy = makeImagePolicy(settings_);
    ImageEncodingOptions options = settings_.image.encoding;
    if (overrides.output) {
        policy.explicitPath = overrides.output;
        policy.overwrite = overrides.overwrite;
        // An unknown extension keeps the configured format.
        options.format = imageFormatFromPath(overrides.output->string()).value_or(options.format);
    }
    const FilenameContext context{std::chrono::system_clock::now(),
                                  std::string(toString(target.kind)), applicationClass(target), 1};
    runAsync(
        [image, options, policy, context](const std::stop_token&) {
            return ScreenshotService::save(*image, options, policy, context);
        },
        [this, image](const Result<std::filesystem::path>& saved) {
            setBusy(false);
            const QImage preview = toQImage(*image);
            if (settings_.image.copyToClipboard) {
                copyToClipboard(preview);
            }
            if (!saved) {
                fail(saved.error());
                return;
            }
            const QString path = QString::fromStdString(saved->string());
            if (const Status status =
                    deps_.history->add({path, false, QDateTime::currentDateTime(), 0});
                !status) {
                logError("application", status.error());
            }
            if (settings_.image.postAction == PostAction::OpenFile) {
                QDesktopServices::openUrl(QUrl::fromLocalFile(path));
            } else if (settings_.image.postAction == PostAction::OpenFolder) {
                QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path).absolutePath()));
            }
            emit screenshotSaved(path, preview);
        });
}

void AppController::startRecording(const CaptureTarget& target, const CaptureOverrides& overrides) {
    if (busy_ || recording()) {
        fail(Error(ErrorCode::InvalidState, "another capture is in progress"));
        return;
    }
    if (!ensureSupported(videoFeature(target.kind))) {
        return;
    }
    const bool interactive = (target.kind == TargetKind::Region && target.region.empty()) ||
                             (target.kind == TargetKind::Window && target.window == 0 &&
                              capabilities().supports(Feature::WindowList));
    if (!interactive) {
        prepare(settings_.capture.countdownSeconds,
                [this, target, overrides] { launchSession(target, overrides); });
        return;
    }
    // Choose first, then count down.
    prepare(0, [this, target, overrides] {
        selectInteractively(target.kind, [this, overrides](const CaptureTarget& chosen,
                                                           const std::shared_ptr<Image>&,
                                                           const Rect&) {
            tick(settings_.capture.countdownSeconds,
                 [this, chosen, overrides] { launchSession(chosen, overrides); });
        });
    });
}

void AppController::launchSession(const CaptureTarget& target, const CaptureOverrides& overrides) {
    RecordingConfig config = makeRecordingConfig(settings_, target, overrides.applications);
    config.applicationName = applicationClass(target);
    if (overrides.output) {
        config.output.explicitPath = overrides.output;
        config.output.overwrite = overrides.overwrite;
        const auto container = containerFromPath(overrides.output->string());
        if (container && *container != config.encoding.container) {
            config.encoding.container = *container;
            Settings adjusted = settings_; // Reuse the codec repair rules.
            adjusted.video.encoding = config.encoding;
            adjusted.sanitize();
            config.encoding = adjusted.video.encoding;
        }
    }
    RecordingDependencies dependencies;
    dependencies.capture = deps_.backend->createVideoCapture();
    dependencies.audio = deps_.audio.get();
    dependencies.writer = deps_.writerFactory();
    session_ = std::make_shared<RecordingSession>(
        std::move(config), std::move(dependencies), [this](RecordingState state) {
            QMetaObject::invokeMethod(
                this, [this, state] { emit recordingStateChanged(state); }, Qt::QueuedConnection);
        });
    progressTimer_.start();
    runAsync(
        [session = session_](const std::stop_token& stop) {
            // Bridges a worker stop request, e.g. at shutdown, to the session.
            const std::stop_callback bridge(stop, [&session] { session->stop(); });
            return session->run();
        },
        [this](const Result<RecordingSummary>& summary) {
            progressTimer_.stop();
            session_.reset();
            setBusy(false);
            emit captureFinished();
            emit recordingStateChanged(RecordingState::Idle);
            if (!summary) {
                fail(summary.error());
                return;
            }
            const QString path = QString::fromStdString(summary->path.string());
            if (const Status status = deps_.history->add(
                    {path, true, QDateTime::currentDateTime(), summary->duration.count()});
                !status) {
                logError("application", status.error());
            }
            if (summary->interruption) {
                fail(*summary->interruption, false);
            }
            emit recordingSaved(path);
        });
}

void AppController::pauseRecording() {
    if (session_) {
        session_->pause();
    }
}
void AppController::resumeRecording() {
    if (session_) {
        session_->resume();
    }
}
void AppController::stopRecording() {
    if (session_) {
        session_->stop();
    }
}

void AppController::performAction(const QString& action) {
    const auto shoot = [this](TargetKind kind) {
        CaptureTarget target;
        target.kind = kind;
        takeScreenshot(target);
    };
    if (action == QLatin1String("show"))
        emit showRequested();
    else if (action == QLatin1String("settings"))
        emit settingsRequested();
    else if (action == QLatin1String("capture-menu"))
        emit menuRequested();
    else if (action == QLatin1String("capture-default"))
        takeScreenshot(defaultTarget());
    else if (action == QLatin1String("capture-desktop"))
        shoot(TargetKind::Desktop);
    else if (action == QLatin1String("capture-monitor"))
        shoot(TargetKind::Monitor);
    else if (action == QLatin1String("capture-region"))
        shoot(TargetKind::Region);
    else if (action == QLatin1String("capture-window"))
        shoot(TargetKind::Window);
    else if (action == QLatin1String("capture-active-window"))
        shoot(TargetKind::ActiveWindow);
    else if (action == QLatin1String("record-stop"))
        stopRecording();
    else if (action == QLatin1String("record-pause")) {
        recordingStatus().state == RecordingState::Paused ? resumeRecording() : pauseRecording();
    } else if (action == QLatin1String("record-toggle")) {
        if (recording()) {
            stopRecording();
            return;
        }
        CaptureTarget target = defaultTarget();
        if (!capabilities().supports(videoFeature(target.kind))) {
            target.kind = TargetKind::Monitor; // Wayland portals cannot share the whole desktop.
        }
        startRecording(target);
    }
}

} // namespace lcs::gui
