// SPDX-License-Identifier: MIT
/// \file SettingsPage.h
/// \brief Advanced configuration, grouped into categories.
#pragma once

#include "gui/AppController.h"

#include <QWidget>

class QFormLayout;
class QTabWidget;

namespace lcs::gui {

/// Edits a working copy; nothing changes until Apply is pressed.
class SettingsPage : public QWidget {
    Q_OBJECT
public:
    explicit SettingsPage(AppController& controller, QWidget* parent = nullptr);

    [[nodiscard]] Settings& working() { return working_; }

public slots:
    void apply();
    void restoreDefaults();
    /// Discards the working copy and rebuilds every widget.
    void reload();

private:
    [[nodiscard]] QFormLayout* addTab(const QString& title);
    void build();
    void buildGeneral();
    void buildImage();
    void buildVideo();
    void buildAudio();
    void buildCapture();
    void buildShortcuts();
    void buildPerformance();
    void buildStorage();
    void buildDiagnostics();
    void addDirectory(QFormLayout& form, const char* name, const QString& label, std::string& value,
                      const QString& defaultPath);

    AppController& controller_;
    Settings saved_; ///< working_ without the unsaved edits.
    Settings working_;
    bool startAtLogin_ = false;
    QTabWidget* tabs_;
};

/// Interface languages: code → native name. An empty code follows the system.
[[nodiscard]] std::vector<std::pair<QString, QString>> availableLanguages();

} // namespace lcs::gui
