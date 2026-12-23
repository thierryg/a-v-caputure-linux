// SPDX-License-Identifier: MIT
#include "gui/MainWindow.h"

#include "core/ProjectInfo.h"
#include "gui/GalleryPage.h"
#include "gui/Icons.h"
#include "gui/Pages.h"
#include "gui/SettingsPage.h"
#include "gui/Text.h"

#include <QAction>
#include <QCloseEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QStackedWidget>
#include <QStatusBar>
#include <QToolBar>

namespace lcs::gui {

MainWindow::MainWindow(AppController& controller, QWidget* parent)
    : QMainWindow(parent), controller_(controller), sidebar_(new QListWidget(this)),
      pages_(new QStackedWidget(this)), image_(new ImagePage(controller)) {
    setWindowTitle(QLatin1String(project::kName));
    setWindowIcon(applicationIcon());

    auto* toolbar = addToolBar(tr("Quick actions"));
    toolbar->setObjectName(QStringLiteral("quickActions"));
    toolbar->setMovable(false);
    toolbar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    const auto quick = [&](const QIcon& actionIcon, const QString& text, const char* action,
                           Feature feature) {
        auto* item = toolbar->addAction(actionIcon, text);
        const auto capability = controller_.capabilities().of(feature);
        item->setEnabled(capability.supported);
        if (!capability.supported) {
            item->setToolTip(Text::of(capability.limitation));
        }
        connect(item, &QAction::triggered, &controller_,
                [this, action] { controller_.performAction(QLatin1String(action)); });
        return item;
    };
    quick(targetIcon(TargetKind::Desktop), tr("Desktop"), "capture-desktop", Feature::ImageDesktop);
    quick(targetIcon(TargetKind::Region), tr("Region"), "capture-region", Feature::ImageRegion);
    quick(targetIcon(TargetKind::Window), tr("Window"), "capture-window", Feature::ImageWindow);
    toolbar->addSeparator();
    auto* record = quick(icon(Glyph::Record), tr("Record"), "record-toggle", Feature::VideoMonitor);
    connect(&controller_, &AppController::recordingStateChanged, record,
            [record](RecordingState state) {
                const bool idle = state == RecordingState::Idle;
                record->setText(idle ? tr("Record") : tr("Stop"));
                record->setIcon(icon(idle ? Glyph::Record : Glyph::Stop));
            });

    const auto add = [this](Glyph glyph, const QString& title, QWidget* page) {
        sidebar_->addItem(new QListWidgetItem(icon(glyph), title));
        pages_->addWidget(page);
    };
    add(Glyph::Camera, tr("Image capture"), image_);
    add(Glyph::Video, tr("Video recording"), new VideoPage(controller));
    add(Glyph::Gallery, tr("Gallery"), new GalleryPage(controller));
    add(Glyph::Sources, tr("Capture sources"), new SourcesPage(controller));
    add(Glyph::Settings, tr("Settings"), new SettingsPage(controller));
    add(Glyph::History, tr("History"), new HistoryPage(controller));
    add(Glyph::Diagnostics, tr("Diagnostics"), new DiagnosticsPage(controller));
    add(Glyph::About, tr("About"), new AboutPage);
    sidebar_->setObjectName(QStringLiteral("sidebar"));
    sidebar_->setIconSize({24, 24});
    sidebar_->setSpacing(2);
    sidebar_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    sidebar_->setFixedWidth(sidebar_->sizeHintForColumn(0) + 36);
    connect(sidebar_, &QListWidget::currentRowChanged, pages_, &QStackedWidget::setCurrentIndex);

    auto* central = new QWidget(this);
    auto* layout = new QHBoxLayout(central);
    layout->setContentsMargins(6, 6, 6, 6);
    layout->addWidget(sidebar_);
    layout->addWidget(pages_, 1);
    setCentralWidget(central);
    showPage(controller.settings().general.defaultMode == CaptureMode::Video ? VideoRecording
                                                                             : ImageCapture);
    resize(1000, 720);

    // On the right; messages about files and settings appear on the left.
    statusBar()->addPermanentWidget(new QLabel(
        controller.backend()
            ? tr("Capture backend: %1").arg(QString::fromStdString(controller.backend()->name()))
            : tr("No capture backend is available. See Diagnostics.")));
    connect(&controller_, &AppController::settingsChanged, this,
            [this] { statusBar()->showMessage(tr("Settings saved"), 4000); });
    connect(&controller_, &AppController::imageCopied, this,
            [this] { statusBar()->showMessage(tr("Image copied to the clipboard"), 4000); });
    connect(&controller_, &AppController::screenshotSaved, this,
            [this](const QString& path, const QImage& preview) {
                image_->showPreview(path, preview);
                statusBar()->showMessage(tr("Image saved: %1").arg(path));
            });
    connect(&controller_, &AppController::recordingSaved, this, [this](const QString& path) {
        statusBar()->showMessage(tr("Video saved: %1").arg(path));
    });
    connect(&controller_, &AppController::countdown, this, [this](int seconds) {
        if (seconds > 0) {
            statusBar()->showMessage(tr("Starting in %n second(s)…", nullptr, seconds));
        }
    });
}

void MainWindow::showPage(Page page) {
    sidebar_->setCurrentRow(page);
}

MainWindow::Page MainWindow::currentPage() const {
    return static_cast<Page>(sidebar_->currentRow());
}

void MainWindow::closeEvent(QCloseEvent* event) {
    if (controller_.recording()) {
        const auto answer = QMessageBox::question(this, tr("Recording in progress"),
                                                  tr("Stop the recording and close the window?"));
        if (answer != QMessageBox::Yes) {
            event->ignore();
            return;
        }
        controller_.stopRecording();
    }
    event->accept();
    emit closed();
}

} // namespace lcs::gui
