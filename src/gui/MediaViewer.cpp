// SPDX-License-Identifier: MIT
#include "gui/MediaViewer.h"

#include "gui/FileActions.h"
#include "gui/Icons.h"
#include "gui/MediaInfoPanel.h"
#include "gui/Text.h"
#include "playback/PictureLoader.h"

#include <QDateTime>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QImageReader>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSlider>
#include <QTime>
#include <QToolButton>
#include <QVBoxLayout>

namespace lcs::gui {
namespace {

constexpr int kClockMs = 100;
constexpr int kRedrawMs = 150;

QString clockText(MediaPlayer::Time time) {
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(time).count();
    constexpr int kHourMs = 3'600'000;
    return QTime(0, 0)
        .addMSecs(static_cast<int>(ms))
        .toString(ms >= kHourMs ? QStringLiteral("H:mm:ss") : QStringLiteral("mm:ss"));
}

} // namespace

/// Qt reads most formats by itself. The program's own decoders cover those whose Qt plug-in
/// is not installed, and videos.
Result<QImage> readPicture(const QString& path, bool video, Size bounds) {
    if (!video) {
        QImageReader reader(path);
        reader.setDecideFormatFromContent(true);
        if (QImage image = reader.read(); !image.isNull()) {
            return image;
        }
    }
    const auto image = loadPicture(path.toStdString(), bounds);
    if (!image) {
        return image.error();
    }
    return toQImage(*image);
}

PictureView::PictureView(QWidget* parent) : QWidget(parent) {
    setMinimumHeight(160);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void PictureView::setPicture(const QImage& picture, const QString& message) {
    picture_ = picture;
    message_ = message;
    update();
}

void PictureView::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.fillRect(rect(), palette().color(QPalette::Base));
    if (picture_.isNull()) {
        painter.setPen(palette().color(QPalette::Text));
        painter.drawText(rect().adjusted(12, 12, -12, -12), Qt::AlignCenter | Qt::TextWordWrap,
                         message_);
        return;
    }
    const qreal ratio = devicePixelRatioF();
    QSizeF size = QSizeF(picture_.size()) / ratio;
    if (size.width() > width() || size.height() > height()) {
        size.scale(QSizeF(this->size()), Qt::KeepAspectRatio);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
    }
    painter.drawImage(
        QRectF(QPointF((width() - size.width()) / 2, (height() - size.height()) / 2), size),
        picture_);
}

void PictureView::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    emit resized();
}

MediaViewer::MediaViewer(AppController& controller, QWidget* parent)
    : QWidget(parent), controller_(controller), view_(new PictureView(this)),
      info_(new MediaInfoPanel(this)), name_(new QLabel(this)), transport_(new QWidget(this)),
      play_(new QToolButton(this)), mute_(new QToolButton(this)),
      slider_(new QSlider(Qt::Horizontal, this)), time_(new QLabel(this)),
      copy_(new QPushButton(icon(Glyph::Copy), tr("Copy the image"), this)),
      actions_(new FileActions(this)) {
    view_->setObjectName(QStringLiteral("mediaView"));
    transport_->setObjectName(QStringLiteral("mediaTransport"));
    play_->setObjectName(QStringLiteral("mediaPlay"));
    slider_->setObjectName(QStringLiteral("mediaSlider"));
    copy_->setObjectName(QStringLiteral("mediaCopy"));

    auto* controls = new QHBoxLayout(transport_);
    controls->setContentsMargins(0, 0, 0, 0);
    play_->setIconSize({24, 24});
    mute_->setIconSize({24, 24});
    mute_->setCheckable(true);
    mute_->setIcon(icon(Glyph::Sound));
    mute_->setToolTip(tr("Mute"));
    controls->addWidget(play_);
    controls->addWidget(slider_, 1);
    controls->addWidget(time_);
    controls->addWidget(mute_);

    name_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    name_->setWordWrap(true);
    auto* media = new QVBoxLayout;
    media->addWidget(view_, 1);
    media->addWidget(transport_);
    auto* top = new QHBoxLayout;
    top->addLayout(media, 1);
    top->addWidget(info_);
    auto* buttons = new QHBoxLayout;
    buttons->addWidget(copy_);
    buttons->addWidget(actions_);
    buttons->addStretch(1);
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addLayout(top, 1);
    layout->addWidget(name_);
    layout->addLayout(buttons);

    connect(play_, &QToolButton::clicked, this, &MediaViewer::togglePlayback);
    connect(mute_, &QToolButton::toggled, this, [this](bool muted) {
        mute_->setIcon(icon(muted ? Glyph::Muted : Glyph::Sound));
        if (player_) {
            player_->setMuted(muted);
        }
    });
    // Covers the mouse and the keyboard; programmatic changes are blocked.
    connect(slider_, &QSlider::valueChanged, this, [this](int value) {
        if (player_) {
            player_->seek(std::chrono::milliseconds(value));
            updateTransport();
        }
    });
    connect(copy_, &QPushButton::clicked, this,
            [this] { controller_.copyToClipboard(view_->picture()); });
    clock_.setInterval(kClockMs);
    connect(&clock_, &QTimer::timeout, this, &MediaViewer::updateTransport);
    redraw_.setInterval(kRedrawMs);
    redraw_.setSingleShot(true);
    connect(&redraw_, &QTimer::timeout, this, [this] {
        if (player_ && !player_->playing()) {
            player_->seek(player_->position());
        }
    });
    connect(view_, &PictureView::resized, this, [this] {
        if (player_) {
            player_->setBounds({view_->pixelSize().width(), view_->pixelSize().height()});
            redraw_.start();
        }
    });
    clear({});
}

MediaViewer::~MediaViewer() = default;

void MediaViewer::hideEvent(QHideEvent* event) {
    if (player_) {
        player_->pause(); // No sound from a page that is not visible.
        updateTransport();
    }
    QWidget::hideEvent(event);
}

void MediaViewer::reset(const QString& path, bool video) {
    ++session_;
    player_.reset();
    clock_.stop();
    redraw_.stop();
    {
        const std::lock_guard lock(frameMutex_);
        frame_ = {};
    }
    key_.clear();
    name_->setText(path);
    info_->clear();
    transport_->setVisible(video);
    copy_->setVisible(!video);
    copy_->setEnabled(false);
    actions_->setFile(path);
}

void MediaViewer::clear(const QString& message) {
    reset({}, false);
    view_->setPicture({}, message);
}

void MediaViewer::showMedia(const QString& path, bool video) {
    const QFileInfo file(path);
    const QString key =
        path + QLatin1Char('|') + QString::number(file.lastModified().toMSecsSinceEpoch());
    if (key == key_) {
        return; // Keeps the position in the video.
    }
    const bool exists = file.isFile();
    reset(path, video && exists);
    key_ = key;
    if (!exists) {
        copy_->setVisible(!video);
        view_->setPicture({}, tr("The file was moved or deleted."));
        return;
    }
    if (video) {
        view_->setPicture({});
        info_->showVideo(path);
        openVideo(path);
        return;
    }
    if (const auto picture = readPicture(path, false)) {
        view_->setPicture(*picture);
        info_->showImage(path, *picture);
        copy_->setEnabled(true);
    } else {
        view_->setPicture({}, Text::explain(picture.error()));
    }
}

void MediaViewer::openVideo(const QString& path) {
    // The callbacks run on the threads of the player.
    const auto post = [this, session = session_](auto action) {
        QMetaObject::invokeMethod(
            this,
            [this, session, action = std::move(action)] {
                if (session == session_) {
                    action();
                }
            },
            Qt::QueuedConnection);
    };
    MediaPlayer::Listener listener;
    listener.frame = [this, post](const Image& image) {
        QImage picture = toQImage(image);
        bool announced = false;
        {
            const std::lock_guard lock(frameMutex_);
            announced = !frame_.isNull();
            frame_ = std::move(picture);
        }
        if (!announced) {
            post([this] { takeFrame(); });
        }
    };
    listener.finished = [this, post] { post([this] { updateTransport(); }); };
    listener.failed = [this, post](const Error& error) {
        post([this, error] {
            updateTransport();
            view_->setPicture({}, Text::explain(error));
        });
    };
    auto opened = MediaPlayer::open(path.toStdString(), std::move(listener));
    play_->setEnabled(opened.ok());
    slider_->setEnabled(opened.ok());
    mute_->setEnabled(opened.ok() && (*opened)->hasAudio());
    if (!opened) {
        view_->setPicture({}, Text::explain(opened.error()));
        updateTransport();
        return;
    }
    player_ = std::move(*opened);
    player_->setMuted(mute_->isChecked());
    player_->setBounds({view_->pixelSize().width(), view_->pixelSize().height()});
    {
        const QSignalBlocker blocker(slider_);
        const auto length =
            std::chrono::duration_cast<std::chrono::milliseconds>(player_->duration());
        slider_->setRange(0, static_cast<int>(length.count()));
        slider_->setSingleStep(1000);
        slider_->setPageStep(5000);
    }
    redraw_.start(); // The first picture may have been decoded before the bounds were known.
    updateTransport();
}

void MediaViewer::takeFrame() {
    QImage picture;
    {
        const std::lock_guard lock(frameMutex_);
        picture = std::exchange(frame_, {});
    }
    if (!picture.isNull()) {
        view_->setPicture(picture);
    }
}

void MediaViewer::togglePlayback() {
    if (!player_) {
        return;
    }
    if (player_->playing()) {
        player_->pause();
    } else {
        player_->play();
    }
    updateTransport();
}

void MediaViewer::updateTransport() {
    const bool playing = player_ && player_->playing();
    if (playing != clock_.isActive()) {
        playing ? clock_.start() : clock_.stop();
    }
    play_->setIcon(icon(playing ? Glyph::Pause : Glyph::Play));
    play_->setToolTip(playing ? tr("Pause") : tr("Play"));
    const auto position = player_ ? player_->position() : MediaPlayer::Time{0};
    const auto duration = player_ ? player_->duration() : MediaPlayer::Time{0};
    if (!slider_->isSliderDown()) {
        const QSignalBlocker blocker(slider_);
        slider_->setValue(static_cast<int>(
            std::chrono::duration_cast<std::chrono::milliseconds>(position).count()));
    }
    time_->setText(QStringLiteral("%1 / %2").arg(clockText(position), clockText(duration)));
}

} // namespace lcs::gui
