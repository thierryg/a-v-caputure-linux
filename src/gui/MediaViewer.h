// SPDX-License-Identifier: MIT
/// \file MediaViewer.h
/// \brief Shows an image or plays a video, with its properties and the actions for the file.
#pragma once

#include "gui/AppController.h"
#include "playback/MediaPlayer.h"

#include <QImage>
#include <QTimer>
#include <QWidget>
#include <mutex>

class QLabel;
class QPushButton;
class QSlider;
class QToolButton;

namespace lcs::gui {

class FileActions;
class MediaInfoPanel;

/// Reads an image, or the first picture of a video. Safe to call from any thread.
[[nodiscard]] Result<QImage> readPicture(const QString& path, bool video, Size bounds = {});

/// Shows an image, reduced to fit but never enlarged.
class PictureView : public QWidget {
    Q_OBJECT
public:
    explicit PictureView(QWidget* parent = nullptr);
    /// \p message appears while there is no image.
    void setPicture(const QImage& picture, const QString& message = {});
    [[nodiscard]] const QImage& picture() const { return picture_; }
    /// Space for a picture, in pixels of the screen.
    [[nodiscard]] QSize pixelSize() const { return size() * devicePixelRatioF(); }

signals:
    void resized();

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    QImage picture_;
    QString message_;
};

/// Shared by the gallery and the history.
class MediaViewer : public QWidget {
    Q_OBJECT
public:
    explicit MediaViewer(AppController& controller, QWidget* parent = nullptr);
    ~MediaViewer() override;

    /// Does nothing if the same version of the file is on display already.
    void showMedia(const QString& path, bool video);
    void clear(const QString& message);
    [[nodiscard]] FileActions& actions() const { return *actions_; }
    /// The player of the current video, or nullptr.
    [[nodiscard]] MediaPlayer* player() const { return player_.get(); }

protected:
    void hideEvent(QHideEvent* event) override;

private:
    /// Ends the playback and prepares the controls for another file.
    void reset(const QString& path, bool video);
    void openVideo(const QString& path);
    void takeFrame();
    void togglePlayback();
    void updateTransport();

    AppController& controller_;
    QString key_; ///< Path and modification time of the file on display.
    PictureView* view_;
    MediaInfoPanel* info_;
    QLabel* name_;
    QWidget* transport_;
    QToolButton* play_;
    QToolButton* mute_;
    QSlider* slider_;
    QLabel* time_;
    QPushButton* copy_;
    FileActions* actions_;
    QTimer clock_;
    QTimer redraw_; ///< Fetches the paused picture again after the view changed its size.

    std::mutex frameMutex_;
    QImage frame_;              ///< Latest picture of the player; a slow interface skips some.
    std::uint64_t session_ = 0; ///< Tells late messages of an earlier player apart.

    std::unique_ptr<MediaPlayer> player_; ///< Last member: its threads use the ones above.
};

} // namespace lcs::gui
