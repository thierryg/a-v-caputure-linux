// SPDX-License-Identifier: MIT
/// \file MainWindow.h
/// \brief Main window: a sidebar and a stack of pages.
#pragma once

#include "gui/AppController.h"

#include <QMainWindow>

class QListWidget;
class QStackedWidget;

namespace lcs::gui {

class ImagePage;
class SettingsPage;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    enum Page {
        ImageCapture,
        VideoRecording,
        Gallery,
        Sources,
        SettingsSection,
        History,
        Diagnostics,
        About
    };

    explicit MainWindow(AppController& controller, QWidget* parent = nullptr);

    void showPage(Page page);
    [[nodiscard]] Page currentPage() const;

signals:
    /// The user closed the window; the application decides whether to quit.
    void closed();

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    AppController& controller_;
    QListWidget* sidebar_;
    QStackedWidget* pages_;
    ImagePage* image_;
};

} // namespace lcs::gui
