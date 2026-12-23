// SPDX-License-Identifier: MIT
/// \file GalleryPage.h
/// \brief Page that presents all captures as a strip of thumbnails.
#pragma once

#include "gui/AppController.h"

#include <QHash>
#include <QImage>
#include <QVector>
#include <QWidget>
#include <thread>

class QListWidget;

namespace lcs::gui {

class MediaViewer;

/// Lists the entries of the history whose files still exist, newest first.
class GalleryPage : public QWidget {
    Q_OBJECT
public:
    explicit GalleryPage(AppController& controller, QWidget* parent = nullptr);
    ~GalleryPage() override;
    void refresh();

protected:
    void showEvent(QShowEvent* event) override;

private:
    struct Entry {
        QString path;
        QString key; ///< Path and modification time: a replaced file is a different entry.
        bool video = false;
    };

    void select(int row);
    void loadThumbnails(QVector<Entry> missing);

    AppController& controller_;
    QVector<Entry> entries_;
    QHash<QString, QImage> thumbnails_; ///< By key.
    MediaViewer* viewer_;
    QListWidget* list_;
    std::jthread loader_; ///< Last member: joined before anything it uses is destroyed.
};

} // namespace lcs::gui
