// SPDX-License-Identifier: MIT
#include "gui/Application.h"

#include "core/Logger.h"
#include "core/ProjectInfo.h"
#include "desktop/Notifier.h"
#include "gui/Text.h"

#include <QApplication>
#include <QLibraryInfo>
#include <QLocale>
#include <QMessageBox>
#include <QStyle>
#include <QStyleFactory>
#include <cstdio>

namespace lcs::gui {

Application::Application(AppController& controller, SingleInstance& instance)
    : controller_(controller) {
    applyLanguage(controller.settings().general.language);
    applyTheme(controller.settings().general.theme);
    QApplication::setQuitOnLastWindowClosed(false);
    connect(&instance, &SingleInstance::actionRequested, &controller_,
            &AppController::performAction);
    connect(&controller_, &AppController::settingsChanged, this, &Application::onSettingsChanged);
    connect(&controller_, &AppController::captureAboutToStart, this, &Application::hideForCapture);
    connect(&controller_, &AppController::captureFinished, this, &Application::restoreAfterCapture);
    connect(&controller_, &AppController::showRequested, this,
            [this] { showWindow(window_ ? window_->currentPage() : MainWindow::ImageCapture); });
    connect(&controller_, &AppController::settingsRequested, this,
            [this] { showWindow(MainWindow::SettingsSection); });
    connect(&controller_, &AppController::menuRequested, this, &Application::showPanel);
    connect(&controller_, &AppController::failed, this, &Application::onFailure);
    connect(&controller_, &AppController::screenshotSaved, this, [this](const QString& path) {
        notify(tr("Image saved"), path);
        finishOneShot(0, path);
    });
    connect(&controller_, &AppController::recordingSaved, this, [this](const QString& path) {
        notify(tr("Video saved"), path);
        finishOneShot(0, path);
    });
}

Application::~Application() = default;

void Application::applyLanguage(const std::string& code) {
    language_ = code;
    QCoreApplication::removeTranslator(&translator_);
    QCoreApplication::removeTranslator(&qtTranslator_);
    const QLocale locale = code.empty() ? QLocale::system() : QLocale(QString::fromStdString(code));
    QLocale::setDefault(locale);
    if (locale.language() == QLocale::English || locale.language() == QLocale::C) {
        return; // Source strings are English.
    }
    if (translator_.load(locale, QStringLiteral("lcs"), QStringLiteral("_"),
                         QStringLiteral(":/i18n"))) {
        QCoreApplication::installTranslator(&translator_);
    } else {
        logWarning("gui", "no translation for this language; using English",
                   {{"language", locale.name().toStdString()}});
    }
    if (qtTranslator_.load(locale, QStringLiteral("qtbase"), QStringLiteral("_"),
                           QLibraryInfo::path(QLibraryInfo::TranslationsPath))) {
        QCoreApplication::installTranslator(&qtTranslator_);
    }
}

void Application::applyTheme(Theme theme) {
    static const QString nativeStyle = QApplication::style()->objectName();
    if (theme == Theme::System) {
        QApplication::setStyle(QStyleFactory::create(nativeStyle));
        QApplication::setPalette(QPalette());
        return;
    }
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    const bool dark = theme == Theme::Dark;
    const QColor window = dark ? QColor(0x2b, 0x2b, 0x2e) : QColor(0xf5, 0xf5, 0xf6);
    const QColor base = dark ? QColor(0x1e, 0x1e, 0x20) : QColor(0xff, 0xff, 0xff);
    const QColor text = dark ? QColor(0xe8, 0xe8, 0xea) : QColor(0x20, 0x20, 0x22);
    const QColor disabled(0x8a, 0x8a, 0x8e);
    QPalette palette(window);
    palette.setColor(QPalette::Window, window);
    palette.setColor(QPalette::Base, base);
    palette.setColor(QPalette::AlternateBase, window);
    palette.setColor(QPalette::Button, dark ? QColor(0x3a, 0x3a, 0x3e) : QColor(0xe9, 0xe9, 0xec));
    palette.setColor(QPalette::ToolTipBase, base);
    palette.setColor(QPalette::PlaceholderText, disabled);
    palette.setColor(QPalette::Highlight, QColor(0x1a, 0x73, 0xe8));
    palette.setColor(QPalette::HighlightedText, Qt::white);
    for (const auto role :
         {QPalette::WindowText, QPalette::Text, QPalette::ButtonText, QPalette::ToolTipText}) {
        palette.setColor(role, text);
        palette.setColor(QPalette::Disabled, role, disabled);
    }
    QApplication::setPalette(palette);
}

void Application::ensureWindow() {
    if (!window_) {
        window_ = std::make_unique<MainWindow>(controller_);
        connect(window_.get(), &MainWindow::closed, this, [this] {
            if (!tray_ || !tray_->active()) {
                QCoreApplication::quit();
            }
        });
    }
}

void Application::showWindow(MainWindow::Page page) {
    ensureWindow();
    window_->showPage(page);
    window_->show();
    window_->raise();
    window_->activateWindow();
}

void Application::showPanel() {
    if (controller_.busy() && !controller_.recording()) {
        return; // The user is already selecting an area, or a capture is being saved.
    }
    if (panel_ && panel_->isVisible()) {
        panel_->present();
        return;
    }
    if (panel_) {
        panel_.release()->deleteLater(); // It may be the sender of the current event.
    }
    panel_ = std::make_unique<CapturePanel>(controller_);
    connect(panel_.get(), &CapturePanel::cancelled, this, [this] {
        if (!controller_.recording()) {
            finishOneShot(2, {});
        }
    });
    connect(panel_.get(), &CapturePanel::settingsRequested, this, [this] {
        oneShot_ = false; // From now on, this is the regular program.
        showWindow(MainWindow::SettingsSection);
    });
    panel_->present();
}

void Application::start(const CommandLine& command) {
    indicator_ = std::make_unique<RecordingIndicator>(controller_);
    countdown_ = std::make_unique<CountdownWindow>(controller_);
    controller_.applyRuntimeSettings();

    oneShot_ =
        command.mode == CommandLine::Mode::Capture || command.mode == CommandLine::Mode::Record ||
        (command.mode == CommandLine::Mode::Action && command.action != QLatin1String("show") &&
         command.action != QLatin1String("settings"));
    if (oneShot_) {
        CaptureOverrides overrides;
        overrides.output = command.output;
        overrides.overwrite = command.overwrite;
        // Queued, so that an immediate failure can still end the event loop.
        QMetaObject::invokeMethod(
            this,
            [this, command, overrides] {
                switch (command.mode) {
                case CommandLine::Mode::Capture:
                    controller_.takeScreenshot(command.target, overrides);
                    break;
                case CommandLine::Mode::Record:
                    controller_.startRecording(command.target, overrides);
                    break;
                default:
                    if (command.action == QLatin1String("record-stop") ||
                        command.action == QLatin1String("record-pause")) {
                        onFailure(Error(ErrorCode::InvalidState, "no recording is running"), true);
                        return;
                    }
                    controller_.performAction(command.action);
                }
            },
            Qt::QueuedConnection);
        return;
    }
    controller_.detectHardware();
    const bool wantsTray = command.mode == CommandLine::Mode::Tray;
    if (wantsTray || controller_.settings().general.trayEnabled) {
        tray_ = std::make_unique<TrayController>(controller_);
        connect(tray_.get(), &TrayController::quitRequested, qApp, &QCoreApplication::quit);
        tray_->setEnabled(true);
    }
    if (command.action == QLatin1String("settings")) {
        showWindow(MainWindow::SettingsSection);
    } else if (!wantsTray) {
        ensureWindow();
        window_->show();
    }
}

void Application::onSettingsChanged() {
    const auto& general = controller_.settings().general;
    applyTheme(general.theme);
    if (!oneShot_) {
        if (general.trayEnabled && !tray_) {
            tray_ = std::make_unique<TrayController>(controller_);
            connect(tray_.get(), &TrayController::quitRequested, qApp, &QCoreApplication::quit);
            tray_->setEnabled(true);
        } else if (!general.trayEnabled && tray_ && window_ && window_->isVisible()) {
            tray_.reset();
        }
    }
    if (general.language != language_) {
        applyLanguage(general.language);
        // Rebuilding is simpler and safer than retranslating every widget. It is deferred
        // because the request usually comes from a widget of the window being replaced.
        QMetaObject::invokeMethod(
            this,
            [this] {
                if (tray_) {
                    tray_ = std::make_unique<TrayController>(controller_);
                    connect(tray_.get(), &TrayController::quitRequested, qApp,
                            &QCoreApplication::quit);
                    tray_->setEnabled(true);
                }
                if (window_) {
                    const auto page = window_->currentPage();
                    const QByteArray geometry = window_->saveGeometry();
                    const bool visible = window_->isVisible();
                    window_.reset();
                    ensureWindow();
                    window_->restoreGeometry(geometry);
                    window_->showPage(page);
                    window_->setVisible(visible);
                }
            },
            Qt::QueuedConnection);
    }
}

void Application::hideForCapture() {
    if (window_ && window_->isVisible() && controller_.settings().capture.hideMainWindow) {
        restoreWindow_ = true;
        window_->hide();
    }
}

void Application::restoreAfterCapture() {
    if (std::exchange(restoreWindow_, false) && window_) {
        window_->show();
    }
}

void Application::notify(const QString& title, const QString& body) const {
    if (controller_.settings().general.notifications) {
        sendDesktopNotification(title, body);
    }
}

void Application::onFailure(const Error& error, bool fatal) {
    const QString text = Text::explain(error);
    if (oneShot_) {
        std::fprintf(stderr, "%s: %s\n", project::kExecutable, error.describe().c_str());
        if (error.code() != ErrorCode::Cancelled) {
            notify(tr("Capture failed"), text);
        }
        if (fatal) {
            finishOneShot(error.code() == ErrorCode::Cancelled ? 2 : 1, {});
        }
        return;
    }
    if (error.code() == ErrorCode::Cancelled) {
        return;
    }
    if (window_ && window_->isVisible()) {
        auto* box = new QMessageBox(fatal ? QMessageBox::Critical : QMessageBox::Warning,
                                    fatal ? tr("Capture failed") : tr("The recording ended early"),
                                    text, QMessageBox::Ok, window_.get());
        box->setInformativeText(fatal ? QString() : tr("The video recorded so far was saved."));
        box->setDetailedText(QString::fromStdString(error.describe()));
        box->setAttribute(Qt::WA_DeleteOnClose);
        box->open();
    } else {
        notify(tr("Capture failed"), text);
    }
}

void Application::finishOneShot(int exitCode, const QString& output) {
    if (!oneShot_) {
        return;
    }
    if (!output.isEmpty()) {
        std::printf("%s\n", qPrintable(output));
        std::fflush(stdout);
    }
    QCoreApplication::exit(exitCode);
}

} // namespace lcs::gui
