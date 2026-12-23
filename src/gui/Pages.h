// SPDX-License-Identifier: MIT
/// \file Pages.h
/// \brief Pages of the main window.
#pragma once

#include "diagnostics/DiagnosticReport.h"
#include "gui/AppController.h"
#include "gui/AudioSelector.h"
#include "gui/TargetSelector.h"

#include <QDialog>
#include <QImage>
#include <QPointer>
#include <QWidget>

class QComboBox;
class QLabel;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QTabBar;
class QTableWidget;

namespace lcs::gui {

class FileActions;
class MediaViewer;

class ImagePage : public QWidget {
    Q_OBJECT
public:
    explicit ImagePage(AppController& controller, QWidget* parent = nullptr);
    void showPreview(const QString& path, const QImage& image);

private:
    void capture(bool chooseFile);

    AppController& controller_;
    Settings draft_; ///< Bound to the quick settings; persisted on each change.
    TargetSelector* target_;
    QLabel* preview_;
    QLabel* path_;
    QPushButton* copy_;
    FileActions* actions_;
    QImage image_; ///< The last capture, in its original size.
};

class VideoPage : public QWidget {
    Q_OBJECT
public:
    explicit VideoPage(AppController& controller, QWidget* parent = nullptr);

private:
    void onState(RecordingState state);
    void onProgress();
    void persist();
    /// Names the GPUs and the hardware encoders found at startup.
    void showHardware();

    AppController& controller_;
    Settings draft_;
    TargetSelector* target_;
    QWidget* options_;
    QComboBox* container_;
    QComboBox* codec_;
    std::unique_ptr<AudioSelector> audio_;
    QPushButton* start_;
    QPushButton* pause_;
    QPushButton* stop_;
    QLabel* status_;
    QLabel* details_;
    QLabel* encoder_;
    QProgressBar* level_;
};

/// Read-only overview of monitors, windows, and audio devices.
class SourcesPage : public QWidget {
    Q_OBJECT
public:
    explicit SourcesPage(AppController& controller, QWidget* parent = nullptr);
    void refresh();

protected:
    void showEvent(QShowEvent* event) override;

private:
    AppController& controller_;
    QTableWidget* monitors_;
    QTableWidget* windows_;
    QTableWidget* audio_;
};

/// Images and videos in separate tabs, with a preview of the selected one.
class HistoryPage : public QWidget {
    Q_OBJECT
public:
    explicit HistoryPage(AppController& controller, QWidget* parent = nullptr);
    void refresh();

protected:
    void showEvent(QShowEvent* event) override;

private:
    /// Lists the entries of the current tab and selects \p path, or else the newest.
    void fill(const QString& path);
    void preview();
    [[nodiscard]] bool videos() const;
    [[nodiscard]] QString selectedPath() const;

    AppController& controller_;
    QTabBar* tabs_;
    QTableWidget* table_;
    MediaViewer* viewer_;
    QPushButton* clear_;
    QString newest_; ///< First entry at the last refresh; tells a new capture apart.
};

class DiagnosticsPage : public QWidget {
    Q_OBJECT
public:
    explicit DiagnosticsPage(AppController& controller, QWidget* parent = nullptr);
    ~DiagnosticsPage() override;

private:
    void probe();
    void refreshLog();

    AppController& controller_;
    QPushButton* probe_;
    QPlainTextEdit* report_;
    QPlainTextEdit* log_;
    std::jthread worker_;
};

/// Modal window with the version, the project page, and the complete license.
class AboutDialog : public QDialog {
    Q_OBJECT
public:
    explicit AboutDialog(QWidget* parent = nullptr);
    /// Opens the dialog, or raises the one that is open already.
    static void present(QWidget* parent);
};

class AboutPage : public QWidget {
    Q_OBJECT
public:
    explicit AboutPage(QWidget* parent = nullptr);
};

} // namespace lcs::gui
