// SPDX-License-Identifier: MIT
/// \file main.cpp
/// \brief Composition root: the only place that names concrete implementations.
#include "audio/AudioServer.h"
#include "capture/portal/PortalCaptureBackend.h"
#ifdef LCS_HAVE_WAYLAND
#include "capture/wayland/WaylandCaptureBackend.h"
#endif
#include "capture/x11/X11CaptureBackend.h"
#include "cli/CommandLine.h"
#include "core/Logger.h"
#include "core/ProjectInfo.h"
#include "desktop/SingleInstance.h"
#include "diagnostics/DiagnosticReport.h"
#include "gui/Application.h"
#include "platform/BackendSelector.h"

#include <QApplication>
#include <QDir>
#include <QScreen>
#include <QSocketNotifier>
#include <csignal>
#include <cstdio>
#include <sys/signalfd.h>

namespace {

using namespace lcs;

constexpr int kExitFailure = 1;
constexpr int kExitUsage = 64; // EX_USAGE from sysexits.h.

void print(const QString& text) {
    std::fputs(text.toUtf8().constData(), stdout);
}

/// Settings given on the command line apply to this process and are never saved.
class OverlaySettingsStore final : public ISettingsStore {
public:
    OverlaySettingsStore(std::unique_ptr<ISettingsStore> base, CommandLine command)
        : base_(std::move(base)), command_(std::move(command)) {}

    Result<Settings> load() override {
        auto settings = base_->load();
        if (!settings) {
            return settings;
        }
        auto& s = *settings;
        if (command_.delaySeconds) {
            s.capture.delaySeconds = *command_.delaySeconds;
            s.capture.countdownSeconds = *command_.delaySeconds;
        } else if (command_.mode == CommandLine::Mode::Record) {
            s.capture.countdownSeconds = 0; // Scripts expect an immediate start.
        }
        if (command_.durationSeconds)
            s.video.stopAfterSeconds = *command_.durationSeconds;
        if (command_.imageFormat)
            s.image.encoding.format = *command_.imageFormat;
        if (command_.container)
            s.video.encoding.container = *command_.container;
        if (command_.cursor)
            s.capture.cursorInImages = s.capture.cursorInVideos = *command_.cursor;
        if (command_.noAudio)
            s.video.recordMicrophone = s.video.recordSystemAudio = false;
        if (command_.backend)
            s.capture.backend = *command_.backend;
        if (command_.audioServer)
            s.capture.audioServer = *command_.audioServer;
        if (command_.logLevel)
            s.diagnostics.logLevel = command_.logLevel->toUpper().toStdString();
        s.sanitize();
        return settings;
    }
    Status save(const Settings& settings) override { return base_->save(settings); }

private:
    std::unique_ptr<ISettingsStore> base_;
    CommandLine command_;
};

/// Must run on the GUI thread, before any worker exists.
std::vector<MonitorInfo> monitorsFromQt() {
    std::vector<MonitorInfo> monitors;
    for (const QScreen* screen : QGuiApplication::screens()) {
        const QRect g = screen->geometry();
        monitors.push_back({screen->name().toStdString(),
                            {g.x(), g.y(), g.width(), g.height()},
                            screen == QGuiApplication::primaryScreen()});
    }
    return monitors;
}

/// Turns SIGINT/SIGTERM into a regular end, so that a recording is finalized. With
/// `stopOnly`, the end of the recording ends the program (--record prints the path first).
std::unique_ptr<QSocketNotifier> handleSignals(gui::AppController& controller, bool stopOnly) {
    sigset_t mask;
    sigemptyset(&mask);
    sigaddset(&mask, SIGINT);
    sigaddset(&mask, SIGTERM);
    const int fd = ::signalfd(-1, &mask, SFD_CLOEXEC | SFD_NONBLOCK);
    auto notifier = std::make_unique<QSocketNotifier>(fd, QSocketNotifier::Read);
    QObject::connect(notifier.get(), &QSocketNotifier::activated, &controller,
                     [fd, stopOnly, &controller] {
                         signalfd_siginfo info{};
                         if (::read(fd, &info, sizeof info) == sizeof info) {
                             if (stopOnly && controller.recording()) {
                                 controller.stopRecording();
                             } else {
                                 // Not quit(): it asks the windows, and a question could block the
                                 // logout.
                                 QCoreApplication::exit(0);
                             }
                         }
                     });
    return notifier;
}

/// Threads inherit the mask, so this runs before any library creates one.
void blockSignals() {
    sigset_t mask;
    sigemptyset(&mask);
    sigaddset(&mask, SIGINT);
    sigaddset(&mask, SIGTERM);
    pthread_sigmask(SIG_BLOCK, &mask, nullptr);
}

int applySettings(ISettingsStore& store, const QStringList& assignments) {
    auto settings = store.load();
    if (!settings) {
        std::fprintf(stderr, "%s\n", settings.error().describe().c_str());
        return kExitFailure;
    }
    for (const auto& assignment : assignments) {
        if (const Status status = applyAssignment(*settings, assignment); !status) {
            std::fprintf(stderr, "%s: %s\n", project::kExecutable,
                         status.error().message().c_str());
            return kExitUsage;
        }
    }
    settings->sanitize();
    if (const Status status = store.save(*settings); !status) {
        std::fprintf(stderr, "%s\n", status.error().describe().c_str());
        return kExitFailure;
    }
    return 0;
}

int listSources(CommandLine::Mode mode, ICaptureBackend* backend,
                const std::optional<Error>& backendError, IAudioBackend& audio) {
    if (mode == CommandLine::Mode::ListAudio) {
        const auto sources = audio.sources();
        if (!sources) {
            std::fprintf(stderr, "%s\n", sources.error().describe().c_str());
            return kExitFailure;
        }
        for (const auto& s : *sources) {
            const char* kind = s.kind == AudioSourceKind::Microphone     ? "microphone"
                               : s.kind == AudioSourceKind::SystemOutput ? "system"
                                                                         : "application";
            std::printf("%s\t%s\t%s\n", kind, s.id.c_str(), s.description.c_str());
        }
        return 0;
    }
    if (!backend) {
        std::fprintf(stderr, "%s\n", backendError->describe().c_str());
        return kExitFailure;
    }
    if (mode == CommandLine::Mode::ListMonitors) {
        const auto monitors = backend->monitorProvider().monitors();
        if (!monitors) {
            std::fprintf(stderr, "%s\n", monitors.error().describe().c_str());
            return kExitFailure;
        }
        for (const auto& m : *monitors) {
            std::printf("%s\t%s%s\n", m.name.c_str(), toString(m.geometry).c_str(),
                        m.primary ? "\tprimary" : "");
        }
        return 0;
    }
    auto* provider = backend->windowProvider();
    if (!provider) {
        std::fprintf(stderr, "windows cannot be listed in a Wayland session\n");
        return kExitFailure;
    }
    const auto windows = provider->windows();
    if (!windows) {
        std::fprintf(stderr, "%s\n", windows.error().describe().c_str());
        return kExitFailure;
    }
    for (const auto& w : *windows) {
        std::printf("0x%llx\t%s\t%s\t%s\n", static_cast<unsigned long long>(w.id),
                    toString(w.geometry).c_str(), w.applicationClass.c_str(), w.title.c_str());
    }
    return 0;
}

} // namespace

// Only a lack of memory can throw here, and nothing sensible is left to do then.
// NOLINTNEXTLINE(bugprone-exception-escape)
int main(int argc, char* argv[]) {
    QStringList arguments;
    for (int i = 0; i < argc; ++i) {
        arguments << QString::fromLocal8Bit(argv[i]);
    }
    auto command = parseCommandLine(arguments);
    if (!command) {
        std::fprintf(stderr, "%s: %s\nTry '%s --help'.\n", project::kExecutable,
                     command.error().message().c_str(), project::kExecutable);
        return kExitUsage;
    }
    using Mode = CommandLine::Mode;
    QCoreApplication::setApplicationName(QLatin1String(project::kExecutable));
    QCoreApplication::setApplicationVersion(QLatin1String(project::kVersion));
    if (command->mode == Mode::Help) {
        QCoreApplication core(argc, argv);
        print(parseCommandLine(arguments)->helpText);
        return 0;
    }
    if (command->mode == Mode::Version) {
        std::printf("%s %s\n", project::kName, project::kVersion);
        return 0;
    }

    Logger::instance().addSink(Logger::stderrSink());
    auto fileStore = std::make_unique<JsonSettingsStore>(JsonSettingsStore::defaultPath());
    if (command->mode == Mode::Set) {
        return applySettings(*fileStore, command->assignments);
    }

    // Numbers NVIDIA cards as the GPU detector does. Set before any thread starts.
    ::setenv("CUDA_DEVICE_ORDER", "PCI_BUS_ID", 0);
    blockSignals(); // Before the hand-over below: it starts the D-Bus thread.
    if (command->mode == Mode::Gui || command->mode == Mode::Tray ||
        command->mode == Mode::Action) {
        // Cheap path for desktop shortcuts: no GUI libraries are initialized.
        const QCoreApplication core(argc, argv);
        const QString action =
            command->mode == Mode::Action ? command->action : QStringLiteral("show");
        if (SingleInstance::forward(action)) {
            return 0;
        }
    }

    QGuiApplication::setDesktopFileName(QLatin1String(project::kApplicationId));
    const QApplication application(argc, argv);
    QCoreApplication::setApplicationName(QLatin1String(project::kExecutable));

    gui::ControllerDependencies dependencies;
    dependencies.environment = detectEnvironment();
    auto store = std::make_unique<OverlaySettingsStore>(std::move(fileStore), *command);
    const auto settings = store->load();
    if (settings) {
        Logger::instance().setLevel(
            parseLogLevel(settings->diagnostics.logLevel).value_or(LogLevel::Info));
        if (settings->diagnostics.logToSyslog) {
            Logger::instance().addSink(Logger::syslogSink());
        }
        if (settings->diagnostics.logToFile) {
            QDir().mkpath(stateDirectory());
            Logger::instance().addSink(Logger::fileSink(
                (stateDirectory() + QStringLiteral("/application.log")).toStdString()));
        }
    }
    const BackendFactories factories{[] { return createX11CaptureBackend(); },
                                     [] { return createPortalCaptureBackend(monitorsFromQt()); },
#ifdef LCS_HAVE_WAYLAND
                                     [] { return createWaylandCaptureBackend(); },
#else
                                     []() -> Result<std::unique_ptr<ICaptureBackend>> {
                                         return Error(ErrorCode::UnsupportedDisplay,
                                                      "this build has no native Wayland support");
                                     },
#endif
                                     [] { return createX11CaptureBackend({}, "XWayland"); }};
    auto backend = selectBackend(
        dependencies.environment.session,
        settings ? settings->capture.backend : BackendPreference::Automatic, factories);
    if (backend) {
        dependencies.backend = std::move(*backend);
    } else {
        dependencies.backendError = backend.error();
    }
    dependencies.audio = selectAudioBackend(
        settings ? settings->capture.audioServer : AudioServer::Automatic, audioServerFactories());

    if (command->mode == Mode::Diagnostics) {
        print(buildDiagnosticReport(dependencies.environment, dependencies.backend.get(),
                                    dependencies.audio.get(), probeEncoders()));
        return 0;
    }
    if (command->mode == Mode::ListMonitors || command->mode == Mode::ListWindows ||
        command->mode == Mode::ListAudio) {
        return listSources(command->mode, dependencies.backend.get(), dependencies.backendError,
                           *dependencies.audio);
    }

    dependencies.store = std::move(store);
    dependencies.history = std::make_unique<HistoryRepository>(HistoryRepository::defaultPath());
    dependencies.writerFactory = createFfmpegMediaWriter;
    dependencies.hardwareDetector = detectHardware;

    SingleInstance instance;
    // Stand-alone --capture and --record runs may coexist with a running instance.
    if (!instance.acquire() && command->mode != Mode::Capture && command->mode != Mode::Record) {
        logWarning("main", "another instance started at the same time");
        return kExitFailure;
    }
    gui::AppController controller(std::move(dependencies));
    gui::Application presentation(controller, instance);
    const auto signalNotifier = handleSignals(controller, command->mode == Mode::Record);
    QObject::connect(&application, &QCoreApplication::aboutToQuit, &controller,
                     &gui::AppController::shutdown);
    presentation.start(*command);
    return QApplication::exec();
}
