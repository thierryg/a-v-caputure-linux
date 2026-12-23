// SPDX-License-Identifier: MIT
/// \file MediaInfoPanel.h
/// \brief Technical properties of the selected image or video.
#pragma once

#include <QImage>
#include <QScrollArea>
#include <QVector>
#include <cstdint>
#include <stop_token>
#include <thread>

class QLabel;

namespace lcs::gui {

/// Number of different colors in \p image, transparency aside; -1 if \p stop was requested.
[[nodiscard]] qint64 countColors(const QImage& image, const std::stop_token& stop = {});

/// Shows what is known at once; slow properties follow from a thread.
class MediaInfoPanel : public QScrollArea {
    Q_OBJECT
public:
    explicit MediaInfoPanel(QWidget* parent = nullptr);
    ~MediaInfoPanel() override;

    void clear();
    void showImage(const QString& path, const QImage& image);
    void showVideo(const QString& path);

private:
    struct Row {
        QString name;
        QString value;
    };
    using Rows = QVector<Row>;

    [[nodiscard]] static Rows fileRows(const QString& path);
    void display(const Rows& rows);
    /// Delivers \p rows from the thread, unless another file was selected meanwhile.
    void post(std::uint64_t request, Rows rows);

    QLabel* text_;
    std::uint64_t request_ = 0;
    std::jthread worker_; ///< Last member: joined before anything it uses is destroyed.
};

} // namespace lcs::gui
