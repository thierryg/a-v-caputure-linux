// SPDX-License-Identifier: MIT
/// \file Application.h
/// \brief Presentation root: windows, theme, language, and process life cycle.
#pragma once

#include "cli/CommandLine.h"
#include "desktop/SingleInstance.h"
#include "gui/AppController.h"
#include "gui/CapturePanel.h"
#include "gui/MainWindow.h"
#include "gui/RecordingIndicator.h"
#include "gui/TrayController.h"

#include <QTranslator>

namespace lcs::gui {

class Application : public QObject {
    Q_OBJECT
public:
    explicit Application(AppController& controller, SingleInstance& instance);
    ~Application() override;

    /// Opens the interface requested by \p command.
    void start(const CommandLine& command);

    /// Installs the translation for \p code; an empty code follows the system locale.
    void applyLanguage(const std::string& code);
    static void applyTheme(Theme theme);

    [[nodiscard]] MainWindow* mainWindow() const { return window_.get(); }

private:
    void ensureWindow();
    void showWindow(MainWindow::Page page);
    void showPanel();
    void onSettingsChanged();
    void hideForCapture();
    void restoreAfterCapture();
    void notify(const QString& title, const QString& body) const;
    void onFailure(const Error& error, bool fatal);
    /// In one-shot mode, quits after the single operation.
    void finishOneShot(int exitCode, const QString& output);

    AppController& controller_;
    QTranslator translator_;
    QTranslator qtTranslator_;
    std::string language_;
    std::unique_ptr<MainWindow> window_;
    std::unique_ptr<RecordingIndicator> indicator_;
    std::unique_ptr<CountdownWindow> countdown_;
    std::unique_ptr<TrayController> tray_;
    std::unique_ptr<CapturePanel> panel_;
    bool oneShot_ = false;
    bool restoreWindow_ = false;
};

} // namespace lcs::gui
