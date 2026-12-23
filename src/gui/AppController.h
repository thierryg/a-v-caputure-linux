// SPDX-License-Identifier: MIT
/// \file AppController.h
/// \brief Facade between the user interface and the use cases.
#pragma once

#include "application/HistoryRepository.h"
#include "application/JobFactory.h"
#include "application/RecordingSession.h"
#include "application/ScreenshotService.h"
#include "configuration/SettingsStore.h"
#include "desktop/GlobalShortcuts.h"
#include "diagnostics/DiagnosticReport.h"
#include "gui/RegionSelector.h"
#include "platform/Environment.h"

#include <QImage>
#include <QObject>
#include <QTimer>
#include <functional>
#include <thread>

namespace lcs::gui {

/// Everything the controller needs, assembled by the composition root (main.cpp).
struct ControllerDependencies {
    Environment environment;
    std::unique_ptr<ICaptureBackend> backend; ///< nullptr when no backend is usable.
    std::optional<Error> backendError;        ///< Why backend is nullptr.
    std::unique_ptr<IAudioBackend> audio;
    std::unique_ptr<ISettingsStore> store;
    std::unique_ptr<HistoryRepository> history;
    std::function<std::unique_ptr<IMediaWriter>()> writerFactory;
    std::function<HardwareReport(const std::stop_token&)> hardwareDetector; ///< May be empty.
};

/// Per-invocation overrides, e.g. from the command line.
struct CaptureOverrides {
    std::optional<std::filesystem::path> output;
    bool overwrite = false;
    std::vector<AudioSource> applications;
};

/// Lives on the GUI thread. Every blocking operation runs on one worker thread;
/// results return through queued calls, so slots never need locking.
class AppController : public QObject {
    Q_OBJECT
public:
    explicit AppController(ControllerDependencies dependencies, QObject* parent = nullptr);
    ~AppController() override;

    [[nodiscard]] const Settings& settings() const { return settings_; }
    /// Persists \p settings and applies what can change at run time.
    void updateSettings(const Settings& settings);
    /// Replaces the content of the clipboard and emits imageCopied().
    void copyToClipboard(const QImage& image);

    [[nodiscard]] const Environment& environment() const { return deps_.environment; }
    [[nodiscard]] ICaptureBackend* backend() const { return deps_.backend.get(); }
    [[nodiscard]] IAudioBackend& audio() const { return *deps_.audio; }
    [[nodiscard]] CapabilityMatrix capabilities() const;
    [[nodiscard]] HistoryRepository& history() const { return *deps_.history; }
    [[nodiscard]] std::vector<MonitorInfo> monitors() const;
    [[nodiscard]] std::vector<WindowInfo> windows() const;

    [[nodiscard]] bool busy() const { return busy_; }
    [[nodiscard]] bool recording() const { return session_ != nullptr; }
    [[nodiscard]] RecordingStatus recordingStatus() const;

    /// Result of detectHardware(), or nothing while the detection runs.
    [[nodiscard]] const std::optional<HardwareReport>& hardware() const { return hardware_; }
    /// Starts the detection on its own thread; hardwareDetected() reports the end.
    void detectHardware();

    /// Default target from the settings.
    [[nodiscard]] CaptureTarget defaultTarget() const;

    /// Applies settings that affect the process: log level and global shortcuts.
    void applyRuntimeSettings();
    [[nodiscard]] const std::map<QString, QString>& shortcutFailures() const {
        return shortcutFailures_;
    }
    [[nodiscard]] QString shortcutMechanism() const;

public slots:
    /// Interactive targets (region, or window without identifier) open the selector first.
    void takeScreenshot(const lcs::CaptureTarget& target,
                        const lcs::gui::CaptureOverrides& overrides = {});
    void startRecording(const lcs::CaptureTarget& target,
                        const lcs::gui::CaptureOverrides& overrides = {});
    void pauseRecording();
    void resumeRecording();
    void stopRecording();
    /// Dispatches an action identifier; see SingleInstance::isKnownAction().
    void performAction(const QString& action);
    /// Finalizes a running recording and joins the worker. Called before exit.
    void shutdown();

signals:
    void settingsChanged();
    void hardwareDetected();
    void busyChanged(bool busy);
    /// The interface should hide its windows before the screen is read, and show them after.
    void captureAboutToStart();
    void captureFinished();
    void countdown(int secondsLeft);
    void imageCopied();
    void screenshotSaved(const QString& path, const QImage& preview);
    void recordingStateChanged(lcs::RecordingState state);
    void recordingProgress();
    void recordingSaved(const QString& path);
    /// \p fatal is false when a usable file was still produced.
    void failed(const lcs::Error& error, bool fatal);
    void showRequested();
    /// The panel that asks what to capture.
    void menuRequested();
    void settingsRequested();

private:
    using Continuation = std::function<void(const CaptureTarget&)>;

    void setBusy(bool busy);
    void fail(const Error& error, bool fatal = true);
    /// Hides windows and counts down, then runs \p next on the GUI thread.
    void prepare(int seconds, std::function<void()> next);
    void tick(int seconds, std::function<void()> next);
    /// Runs \p work on the worker thread and \p done, with its result, on the GUI thread.
    template <typename Work, typename Done>
    void runAsync(Work work, Done done);
    /// Freezes the desktop and lets the user choose; yields the target and the frozen image.
    void selectInteractively(TargetKind kind,
                             std::function<void(CaptureTarget, std::shared_ptr<Image>, Rect)> next);
    void storeImage(const std::shared_ptr<Image>& image, const CaptureTarget& target,
                    const CaptureOverrides& overrides);
    void launchSession(const CaptureTarget& target, const CaptureOverrides& overrides);
    [[nodiscard]] bool ensureSupported(Feature feature);
    [[nodiscard]] std::string applicationClass(const CaptureTarget& target) const;

    ControllerDependencies deps_;
    Settings settings_;
    std::unique_ptr<IGlobalShortcuts> shortcuts_;
    std::map<QString, QString> shortcutFailures_;
    std::unique_ptr<RegionSelector> selector_;
    std::shared_ptr<RecordingSession> session_;
    QTimer progressTimer_;
    std::optional<HardwareReport> hardware_;
    bool busy_ = false;
    bool shuttingDown_ = false;
    std::jthread detector_;
    std::jthread worker_; ///< Last member: joined before anything it uses is destroyed.
};

/// Shares no memory with \p image. \p image must be RGBA or BGRx/BGRA.
[[nodiscard]] QImage toQImage(const Image& image);

} // namespace lcs::gui
