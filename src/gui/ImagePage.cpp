// SPDX-License-Identifier: MIT
#include "encoding/image/ImageEncoder.h"
#include "gui/FileActions.h"
#include "gui/Forms.h"
#include "gui/Icons.h"
#include "gui/Pages.h"

#include <QDesktopServices>
#include <QFileDialog>
#include <QFileInfo>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QUrl>
#include <QVBoxLayout>

namespace lcs::gui {

ImagePage::ImagePage(AppController& controller, QWidget* parent)
    : QWidget(parent), controller_(controller), draft_(controller.settings()),
      target_(new TargetSelector(controller, CaptureMode::Image, this)), preview_(new QLabel(this)),
      path_(new QLabel(this)),
      copy_(new QPushButton(icon(Glyph::Copy), tr("Copy the image"), this)),
      actions_(new FileActions(this)) {
    auto* layout = new QVBoxLayout(this);
    auto* targetBox = new QGroupBox(tr("What to capture"), this);
    (new QVBoxLayout(targetBox))->addWidget(target_);
    layout->addWidget(targetBox);

    auto* optionBox = new QGroupBox(tr("Options"), this);
    auto* form = new QFormLayout(optionBox);
    const auto persist = [this] {
        Settings next = controller_.settings();
        next.image.encoding.format = draft_.image.encoding.format;
        next.capture.delaySeconds = draft_.capture.delaySeconds;
        next.capture.cursorInImages = draft_.capture.cursorInImages;
        next.image.copyToClipboard = draft_.image.copyToClipboard;
        controller_.updateSettings(next);
    };
    addEnum<ImageFormat>(*form, "quickImageFormat", tr("Format:"), draft_.image.encoding.format,
                         persist, [](ImageFormat f) { return isAvailable(f); });
    addSpin(*form, "quickDelay", tr("Delay:"), draft_.capture.delaySeconds, 0, 60, tr(" s"),
            tr("None"), persist);
    auto* cursor = addCheck(*form, "quickCursor", tr("Include the cursor"),
                            draft_.capture.cursorInImages, persist);
    cursor->setEnabled(controller.capabilities().supports(Feature::CursorToggle));
    addCheck(*form, "quickClipboard", tr("Copy to the clipboard"), draft_.image.copyToClipboard,
             persist);
    layout->addWidget(optionBox);

    auto* buttons = new QHBoxLayout;
    auto* capture = new QPushButton(icon(Glyph::Camera), tr("Capture"), this);
    capture->setObjectName(QStringLiteral("captureButton"));
    capture->setDefault(true);
    capture->setMinimumHeight(44);
    auto* captureAs = new QPushButton(tr("Capture as…"), this);
    captureAs->setMinimumHeight(44);
    buttons->addWidget(capture, 2);
    buttons->addWidget(captureAs, 1);
    layout->addLayout(buttons);

    preview_->setAlignment(Qt::AlignCenter);
    preview_->setMinimumHeight(140);
    preview_->setFrameShape(QFrame::StyledPanel);
    preview_->setText(tr("The last capture appears here."));
    layout->addWidget(preview_, 1);
    path_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    path_->setWordWrap(true);
    copy_->setObjectName(QStringLiteral("copyButton"));
    copy_->setEnabled(false);
    layout->addWidget(path_);
    auto* result = new QHBoxLayout;
    result->addWidget(copy_);
    result->addWidget(actions_);
    result->addStretch(1);
    layout->addLayout(result);
    connect(copy_, &QPushButton::clicked, this, [this] { controller_.copyToClipboard(image_); });

    connect(capture, &QPushButton::clicked, this, [this] { this->capture(false); });
    connect(captureAs, &QPushButton::clicked, this, [this] { this->capture(true); });
    const bool usable = controller.backend() != nullptr;
    capture->setEnabled(usable);
    captureAs->setEnabled(usable);
    connect(&controller, &AppController::busyChanged, this, [capture, captureAs](bool busy) {
        capture->setEnabled(!busy);
        captureAs->setEnabled(!busy);
    });
}

void ImagePage::capture(bool chooseFile) {
    CaptureOverrides overrides;
    if (chooseFile) {
        QStringList filters;
        for (const auto format : availableImageFormats()) {
            filters << QStringLiteral("%1 (*.%2)")
                           .arg(Text::of(format), QString::fromLatin1(extensionOf(format).data()));
        }
        QString selected =
            QStringLiteral("%1 (*.%2)")
                .arg(Text::of(draft_.image.encoding.format),
                     QString::fromLatin1(extensionOf(draft_.image.encoding.format).data()));
        const auto options = controller_.settings().general.confirmOverwrite
                                 ? QFileDialog::Options()
                                 : QFileDialog::DontConfirmOverwrite;
        QString file = QFileDialog::getSaveFileName(
            this, tr("Save the capture"),
            QString::fromStdString(imageDirectory(controller_.settings()).string()),
            filters.join(QStringLiteral(";;")), &selected, options);
        if (file.isEmpty()) {
            return;
        }
        if (QFileInfo(file).suffix().isEmpty()) {
            file += QLatin1Char('.') +
                    QString::fromLatin1(extensionOf(draft_.image.encoding.format).data());
        }
        overrides.output = file.toStdString();
        overrides.overwrite = true; // The dialog, or the user's setting, authorized it.
    }
    controller_.takeScreenshot(target_->target(), overrides);
}

void ImagePage::showPreview(const QString& path, const QImage& image) {
    preview_->setPixmap(QPixmap::fromImage(image.scaled(
        preview_->size() - QSize(8, 8), Qt::KeepAspectRatio, Qt::SmoothTransformation)));
    image_ = image;
    copy_->setEnabled(true);
    actions_->setFile(path);
    path_->setText(tr("Saved to %1").arg(path));
}

} // namespace lcs::gui
