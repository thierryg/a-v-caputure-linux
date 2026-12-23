// SPDX-License-Identifier: MIT
#include "gui/MediaInfoPanel.h"

#include "gui/Text.h"
#include "playback/MediaInfo.h"

#include <QDateTime>
#include <QFileInfo>
#include <QLabel>
#include <QLocale>
#include <QTime>
#include <bitset>
#include <cmath>
#include <memory>
#include <numeric>

namespace lcs::gui {
namespace {

constexpr int kWidth = 250;
constexpr std::size_t kColors = std::size_t{1} << 24U;

QString resolution(int width, int height) {
    const int divisor = std::max(1, std::gcd(width, height));
    QString text = QStringLiteral("%1 × %2").arg(width).arg(height);
    // Only common ratios mean something to a reader; 683:384 does not.
    constexpr int kLargestTerm = 64;
    if (width / divisor <= kLargestTerm && height / divisor <= kLargestTerm) {
        text += QStringLiteral(" (%1:%2)").arg(width / divisor).arg(height / divisor);
    }
    return text;
}

QString megapixels(int width, int height) {
    constexpr double kMega = 1e6;
    return MediaInfoPanel::tr("%1 MP").arg(
        QLocale().toString(width * 1.0 * height / kMega, 'f', 2));
}

} // namespace

qint64 countColors(const QImage& image, const std::stop_token& stop) {
    const QImage pixels = image.convertToFormat(QImage::Format_RGB32);
    const auto seen = std::make_unique<std::bitset<kColors>>();
    for (int y = 0; y < pixels.height(); ++y) {
        if (stop.stop_requested()) {
            return -1;
        }
        const auto* row = reinterpret_cast<const QRgb*>(pixels.constScanLine(y));
        for (int x = 0; x < pixels.width(); ++x) {
            seen->set(row[x] & 0xffffffU & (kColors - 1));
        }
    }
    return static_cast<qint64>(seen->count());
}

MediaInfoPanel::MediaInfoPanel(QWidget* parent) : QScrollArea(parent), text_(new QLabel) {
    text_->setObjectName(QStringLiteral("mediaInfo"));
    text_->setTextFormat(Qt::RichText);
    text_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    text_->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    text_->setWordWrap(true);
    text_->setMargin(8);
    setWidget(text_);
    setWidgetResizable(true);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setFixedWidth(kWidth);
}

MediaInfoPanel::~MediaInfoPanel() = default;

void MediaInfoPanel::clear() {
    ++request_;
    worker_ = {};
    text_->clear();
}

MediaInfoPanel::Rows MediaInfoPanel::fileRows(const QString& path) {
    const QFileInfo file(path);
    return {{tr("File"), file.fileName()},
            {tr("Date"), QLocale().toString(file.lastModified(), QLocale::ShortFormat)},
            {tr("File size"), QLocale().formattedDataSize(file.size())}};
}

void MediaInfoPanel::display(const Rows& rows) {
    QString html = QStringLiteral("<h3>%1</h3>").arg(tr("Information").toHtmlEscaped());
    for (const auto& row : rows) {
        if (!row.value.isEmpty()) {
            html += QStringLiteral("<p style=\"margin:0 0 6px 0\"><b>%1</b><br>%2</p>")
                        .arg(row.name.toHtmlEscaped(), row.value.toHtmlEscaped());
        }
    }
    text_->setText(html);
}

void MediaInfoPanel::post(std::uint64_t request, Rows rows) {
    QMetaObject::invokeMethod(
        this,
        [this, request, rows = std::move(rows)] {
            if (request == request_) {
                display(rows);
            }
        },
        Qt::QueuedConnection);
}

void MediaInfoPanel::showImage(const QString& path, const QImage& image) {
    clear();
    Rows rows = fileRows(path);
    rows << Row{tr("Format"), QFileInfo(path).suffix().toUpper()}
         << Row{tr("Resolution"), resolution(image.width(), image.height())}
         << Row{tr("Pixels"), megapixels(image.width(), image.height())};
    const bool alpha = image.hasAlphaChannel();
    // Unused bytes of a pixel do not count.
    const int depth = image.depth() == 32 && !alpha ? 24 : image.depth();
    rows << Row{tr("Color depth"), tr("%n bit(s) per pixel", nullptr, depth)}
         << Row{tr("Transparency"), alpha ? tr("Yes") : tr("No")};
    display(rows + Rows{{tr("Colors used"), tr("Counting…")}});
    worker_ =
        std::jthread([this, rows, image, request = request_](const std::stop_token& stop) mutable {
            const qint64 colors = countColors(image, stop);
            if (colors >= 0) {
                rows << Row{tr("Colors used"), QLocale().toString(colors)};
                post(request, std::move(rows));
            }
        });
}

void MediaInfoPanel::showVideo(const QString& path) {
    clear();
    const Rows known = fileRows(path);
    display(known);
    worker_ = std::jthread([this, path, rows = known,
                            request = request_](const std::stop_token& stop) mutable {
        const auto info = readVideoInfo(path.toStdString(), stop);
        if (stop.stop_requested()) {
            return;
        }
        if (!info) {
            rows << Row{tr("Format"), Text::explain(info.error())};
            post(request, std::move(rows));
            return;
        }
        const QLocale locale;
        const auto text = [](const std::string& value) { return QString::fromStdString(value); };
        rows << Row{tr("Format"), text(info->container)}
             << Row{tr("Resolution"), resolution(info->size.width, info->size.height)}
             << Row{tr("Duration"), QTime(0, 0)
                                        .addMSecs(static_cast<int>(info->duration.count()))
                                        .toString(QStringLiteral("HH:mm:ss.zzz"))};
        if (info->framesPerSecond > 0) {
            rows << Row{tr("Frames per second"),
                        locale.toString(std::round(info->framesPerSecond * 100) / 100, 'g', 6)};
        }
        if (info->frames > 0) {
            rows << Row{tr("Number of frames"), locale.toString(qint64{info->frames})};
        }
        rows << Row{tr("Video codec"), text(info->codec)};
        if (info->bitsPerChannel > 0) {
            const qint64 colors = qint64{1} << (3 * info->bitsPerChannel);
            rows << Row{tr("Color depth"),
                        tr("%n bit(s) per channel", nullptr, info->bitsPerChannel)}
                 << Row{tr("Possible colors"), locale.toString(colors)};
        }
        rows << Row{tr("Pixel format"), text(info->pixelFormat)}
             << Row{tr("Color space"), text(info->colorSpace)};
        if (info->bitRate > 0) {
            rows << Row{
                tr("Bit rate"),
                tr("%1 kbit/s").arg(locale.toString(static_cast<qint64>(info->bitRate / 1000)))};
        }
        if (info->audio) {
            rows << Row{tr("Sound"),
                        QStringLiteral("%1, %2, %3")
                            .arg(text(info->audio->codec),
                                 tr("%1 Hz").arg(locale.toString(info->audio->sampleRate)),
                                 tr("%n channel(s)", nullptr, info->audio->channels))};
        } else {
            rows << Row{tr("Sound"), tr("None")};
        }
        post(request, std::move(rows));
    });
}

} // namespace lcs::gui
