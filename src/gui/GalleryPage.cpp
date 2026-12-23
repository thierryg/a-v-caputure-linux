// SPDX-License-Identifier: MIT
#include "gui/GalleryPage.h"

#include "gui/FileActions.h"
#include "gui/MediaViewer.h"

#include <QFileInfo>
#include <QListWidget>
#include <QPainter>
#include <QScrollBar>
#include <QSet>
#include <QSignalBlocker>
#include <QVBoxLayout>

namespace lcs::gui {
namespace {

constexpr QSize kThumbnail{128, 80};

/// Centers \p picture on a canvas of a fixed size, so that all items line up.
QImage makeThumbnail(const QImage& picture, bool video) {
    QImage canvas(kThumbnail, QImage::Format_ARGB32_Premultiplied);
    canvas.fill(Qt::transparent);
    QPainter painter(&canvas);
    painter.setRenderHint(QPainter::Antialiasing);
    if (!picture.isNull()) {
        const QImage small =
            picture.width() > kThumbnail.width() || picture.height() > kThumbnail.height()
                ? picture.scaled(kThumbnail, Qt::KeepAspectRatio, Qt::SmoothTransformation)
                : picture;
        painter.drawImage((kThumbnail.width() - small.width()) / 2,
                          (kThumbnail.height() - small.height()) / 2, small);
    }
    if (video) { // A play symbol tells videos from images.
        const QPointF center(kThumbnail.width() / 2.0, kThumbnail.height() / 2.0);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(0, 0, 0, 160));
        painter.drawEllipse(center, 16, 16);
        painter.setBrush(Qt::white);
        painter.drawPolygon(
            QPolygonF({center + QPointF(-5, -8), center + QPointF(9, 0), center + QPointF(-5, 8)}));
    }
    return canvas;
}

} // namespace

GalleryPage::GalleryPage(AppController& controller, QWidget* parent)
    : QWidget(parent), controller_(controller), viewer_(new MediaViewer(controller, this)),
      list_(new QListWidget(this)) {
    list_->setObjectName(QStringLiteral("galleryList"));
    list_->setViewMode(QListView::IconMode);
    list_->setFlow(QListView::LeftToRight);
    list_->setWrapping(false);
    list_->setMovement(QListView::Static);
    list_->setIconSize(kThumbnail);
    list_->setGridSize(kThumbnail + QSize(16, 14));
    list_->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    list_->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list_->setFixedHeight(kThumbnail.height() + 22 +
                          list_->horizontalScrollBar()->sizeHint().height());

    auto* layout = new QVBoxLayout(this);
    layout->addWidget(viewer_, 1);
    layout->addWidget(list_);
    connect(list_, &QListWidget::currentRowChanged, this, &GalleryPage::select);
    connect(list_, &QListWidget::itemDoubleClicked, &viewer_->actions(), &FileActions::open);
    const auto refreshIfVisible = [this] {
        if (isVisible()) {
            refresh();
        }
    };
    connect(&controller, &AppController::screenshotSaved, this, refreshIfVisible);
    connect(&controller, &AppController::recordingSaved, this, refreshIfVisible);
    select(-1);
}

GalleryPage::~GalleryPage() = default;

void GalleryPage::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    refresh();
}

void GalleryPage::refresh() {
    QVector<Entry> found;
    QSet<QString> paths;
    for (const auto& entry : controller_.history().entries()) {
        const QFileInfo file(entry.path);
        if (!paths.contains(entry.path) && file.isFile()) {
            paths.insert(entry.path);
            found.append({entry.path,
                          entry.path + QLatin1Char('|') +
                              QString::number(file.lastModified().toMSecsSinceEpoch()),
                          entry.video});
        }
    }
    const auto sameKey = [](const Entry& a, const Entry& b) { return a.key == b.key; };
    if (std::equal(found.begin(), found.end(), entries_.begin(), entries_.end(), sameKey)) {
        return; // Keeps the selection and the position in the video.
    }
    // A new capture is what the user wants to see; otherwise keep the selection.
    const bool newest =
        entries_.isEmpty() || (!found.isEmpty() && found.first().key != entries_.first().key);
    const int row = list_->currentRow();
    const QString selected = newest || row < 0 ? QString() : entries_[row].key;
    entries_ = std::move(found);

    int next = entries_.isEmpty() ? -1 : 0;
    QVector<Entry> missing;
    {
        const QSignalBlocker blocker(list_);
        list_->clear();
        for (int i = 0; i < entries_.size(); ++i) {
            const Entry& entry = entries_[i];
            auto* item = new QListWidgetItem(list_);
            item->setToolTip(QFileInfo(entry.path).fileName());
            const auto known = thumbnails_.constFind(entry.key);
            if (known == thumbnails_.constEnd()) {
                missing.append(entry);
            }
            item->setIcon(QPixmap::fromImage(
                known == thumbnails_.constEnd() ? makeThumbnail({}, entry.video) : *known));
            if (entry.key == selected) {
                next = i;
            }
        }
        list_->setCurrentRow(next);
    }
    select(next);
    loadThumbnails(std::move(missing));
}

void GalleryPage::loadThumbnails(QVector<Entry> missing) {
    loader_ = {}; // Waits for the thumbnail in progress at most.
    if (missing.isEmpty()) {
        return;
    }
    loader_ = std::jthread([this, missing = std::move(missing)](const std::stop_token& stop) {
        for (const auto& entry : missing) {
            if (stop.stop_requested()) {
                return;
            }
            const auto picture =
                readPicture(entry.path, entry.video, {kThumbnail.width(), kThumbnail.height()});
            QImage thumbnail = makeThumbnail(picture ? *picture : QImage(), entry.video);
            QMetaObject::invokeMethod(
                this,
                [this, key = entry.key, thumbnail = std::move(thumbnail)] {
                    thumbnails_.insert(key, thumbnail);
                    for (int i = 0; i < entries_.size(); ++i) {
                        if (entries_[i].key == key) {
                            list_->item(i)->setIcon(QPixmap::fromImage(thumbnail));
                        }
                    }
                },
                Qt::QueuedConnection);
        }
    });
}

void GalleryPage::select(int row) {
    if (row < 0 || row >= entries_.size()) {
        viewer_->clear(tr("No capture yet. Your images and videos will be shown here."));
        return;
    }
    viewer_->showMedia(entries_[row].path, entries_[row].video);
}

} // namespace lcs::gui
