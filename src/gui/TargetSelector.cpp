// SPDX-License-Identifier: MIT
#include "gui/TargetSelector.h"

#include "gui/Icons.h"
#include "gui/Text.h"

#include <QButtonGroup>
#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QToolButton>
#include <QVBoxLayout>

namespace lcs::gui {

TargetSelector::TargetSelector(AppController& controller, CaptureMode mode, QWidget* parent)
    : QWidget(parent), controller_(controller), mode_(mode), group_(new QButtonGroup(this)),
      detailLabel_(new QLabel(this)), monitors_(new QComboBox(this)),
      windows_(new QComboBox(this)) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins({});
    auto* row = new QHBoxLayout;
    const auto capabilities = controller.capabilities();
    for (const auto kind : allValues<TargetKind>()) {
        auto* button = new QToolButton(this);
        button->setText(Text::of(kind));
        button->setIcon(targetIcon(kind));
        button->setIconSize({40, 40});
        button->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        button->setCheckable(true);
        button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        button->setObjectName(QStringLiteral("target-") +
                              QString::fromLatin1(toString(kind).data()));
        const auto capability =
            capabilities.of(mode == CaptureMode::Image ? imageFeature(kind) : videoFeature(kind));
        button->setEnabled(capability.supported);
        button->setToolTip(Text::of(capability.limitation));
        group_->addButton(button, static_cast<int>(kind));
        buttons_[kind] = button;
        row->addWidget(button);
    }
    layout->addLayout(row);

    monitors_->setObjectName(QStringLiteral("monitorCombo"));
    windows_->setObjectName(QStringLiteral("windowCombo"));
    windows_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    windows_->setMinimumContentsLength(30);
    auto* details = new QHBoxLayout;
    details->addWidget(detailLabel_);
    details->addWidget(monitors_, 1);
    details->addWidget(windows_, 1);
    layout->addLayout(details);

    const TargetKind preferred = controller.settings().capture.target;
    QToolButton* initial = buttons_[preferred]->isEnabled() ? buttons_[preferred] : nullptr;
    for (const auto kind : allValues<TargetKind>()) {
        if (!initial && buttons_[kind]->isEnabled()) {
            initial = buttons_[kind];
        }
    }
    if (initial) {
        initial->setChecked(true);
    }
    connect(group_, &QButtonGroup::idClicked, this, [this] {
        refresh();
        updateDetails();
    });
    refresh();
    updateDetails();
}

void TargetSelector::refresh() {
    const QString monitor = monitors_->count() > 0
                                ? monitors_->currentData().toString()
                                : QString::fromStdString(controller_.settings().capture.monitor);
    monitors_->clear();
    monitors_->addItem(tr("Primary monitor"), QString());
    for (const auto& m : controller_.monitors()) {
        const QString name = QString::fromStdString(m.name);
        monitors_->addItem(QStringLiteral("%1 — %2 × %3 (%4, %5)")
                               .arg(name)
                               .arg(m.geometry.width)
                               .arg(m.geometry.height)
                               .arg(m.geometry.x)
                               .arg(m.geometry.y),
                           name);
    }
    monitors_->setCurrentIndex(std::max(0, monitors_->findData(monitor)));

    const auto window = windows_->currentData();
    windows_->clear();
    windows_->addItem(tr("Pick with the mouse"), QVariant::fromValue<qulonglong>(0));
    for (const auto& w : controller_.windows()) {
        const QString title =
            QString::fromStdString(w.title.empty() ? w.applicationClass : w.title);
        windows_->addItem(w.minimized ? tr("%1 (minimized)").arg(title) : title,
                          QVariant::fromValue<qulonglong>(w.id));
    }
    windows_->setCurrentIndex(std::max(0, windows_->findData(window)));
}

void TargetSelector::updateDetails() {
    const auto kind = static_cast<TargetKind>(group_->checkedId());
    const bool canList = controller_.capabilities().supports(Feature::WindowList);
    // On Wayland the portal dialog chooses the monitor of a recording and every window.
    const bool portalChooses = !canList && mode_ == CaptureMode::Video;
    monitors_->setVisible(kind == TargetKind::Monitor && !portalChooses);
    windows_->setVisible(kind == TargetKind::Window && canList);
    QString text;
    switch (kind) {
    case TargetKind::Desktop:
        text = mode_ == CaptureMode::Video ? tr("All monitors are recorded as one picture.")
                                           : tr("All monitors are captured as one picture.");
        break;
    case TargetKind::Monitor:
        text = portalChooses ? QString() : tr("Monitor:");
        break;
    case TargetKind::Region:
        text = tr("You will select the area on screen after you start the capture.");
        break;
    case TargetKind::Window:
        text = canList ? tr("Window:") : QString();
        break;
    case TargetKind::ActiveWindow:
        text = tr("The window that has the focus is captured.");
        break;
    }
    if (text.isEmpty()) {
        text = tr("Your desktop will ask which source to share.");
    }
    detailLabel_->setText(text);
}

CaptureTarget TargetSelector::target() const {
    CaptureTarget target;
    target.kind = group_->checkedId() >= 0 ? static_cast<TargetKind>(group_->checkedId())
                                           : TargetKind::Desktop;
    if (target.kind == TargetKind::Monitor) {
        target.monitor = monitors_->currentData().toString().toStdString();
    } else if (target.kind == TargetKind::Window) {
        target.window = windows_->currentData().toULongLong();
    }
    return target;
}

} // namespace lcs::gui
