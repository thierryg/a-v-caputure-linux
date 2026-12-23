// SPDX-License-Identifier: MIT
#include "gui/FileActions.h"

#include "core/Logger.h"

#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QIcon>
#include <QMenu>
#include <QMessageBox>
#include <QMimeDatabase>
#include <QPushButton>
#include <QUrl>

namespace lcs::gui {
namespace {

QIcon iconOf(const ExternalApplication& application) {
    return QDir::isAbsolutePath(application.icon) ? QIcon(application.icon)
                                                  : QIcon::fromTheme(application.icon);
}

} // namespace

FileActions::FileActions(QWidget* parent)
    : QWidget(parent), open_(new QPushButton(tr("Open"), this)),
      with_(new QPushButton(tr("Open with"), this)),
      gimp_(new QPushButton(tr("Open in GIMP"), this)),
      folder_(new QPushButton(tr("Show in the folder"), this)), menu_(new QMenu(this)),
      // Distribution package, Flatpak, and Snap.
      gimpApplication_(
          findApplication({QStringLiteral("gimp.desktop"), QStringLiteral("org.gimp.GIMP.desktop"),
                           QStringLiteral("gimp_gimp.desktop")})) {
    open_->setObjectName(QStringLiteral("openFile"));
    with_->setObjectName(QStringLiteral("openWith"));
    gimp_->setObjectName(QStringLiteral("openInGimp"));
    folder_->setObjectName(QStringLiteral("showInFolder"));
    open_->setToolTip(tr("Opens the file in the default application."));
    folder_->setToolTip(tr("Opens the file manager and selects the file."));
    with_->setMenu(menu_);
    if (gimpApplication_) {
        gimp_->setIcon(iconOf(*gimpApplication_));
    } else {
        gimp_->setToolTip(tr("GIMP is not installed."));
    }
    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    for (auto* button : {open_, with_, gimp_, folder_}) {
        layout->addWidget(button);
    }
    connect(open_, &QPushButton::clicked, this, &FileActions::open);
    connect(gimp_, &QPushButton::clicked, this, [this] { launch(*gimpApplication_); });
    connect(menu_, &QMenu::aboutToShow, this, &FileActions::fillMenu);
    connect(folder_, &QPushButton::clicked, this, [this] {
        if (QFileInfo::exists(path_)) {
            showInFileManager(path_);
        } else { // The folder may still help to find a file that was renamed.
            QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path_).absolutePath()));
        }
    });
    setFile({});
}

void FileActions::setFile(const QString& path) {
    path_ = path;
    const bool exists = !path.isEmpty() && QFileInfo::exists(path);
    open_->setEnabled(exists);
    with_->setEnabled(exists);
    gimp_->setEnabled(exists && gimpApplication_);
    gimp_->setVisible(path.isEmpty() || QMimeDatabase().mimeTypeForFile(path).name().startsWith(
                                            QLatin1String("image/")));
    folder_->setEnabled(!path.isEmpty() && QFileInfo(path).absoluteDir().exists());
}

void FileActions::open() {
    if (open_->isEnabled()) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(path_));
    }
}

void FileActions::launch(const ExternalApplication& application) {
    if (const Status status = openWith(application, path_); !status) {
        logError("gui.open", status.error());
        QMessageBox::warning(window(), tr("Open with"),
                             tr("%1 could not be started.").arg(application.name));
    }
}

void FileActions::fillMenu() {
    menu_->clear();
    for (const auto& application : applicationsFor(path_)) {
        QString label = application.name;
        label.replace(QLatin1Char('&'), QStringLiteral("&&"));
        menu_->addAction(iconOf(application), label, this,
                         [this, application] { launch(application); });
    }
    menu_->addSeparator();
    menu_->addAction(tr("Other application…"), this, [this] { openWithChooser(path_); });
}

} // namespace lcs::gui
