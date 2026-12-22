// SPDX-License-Identifier: MIT
/// \file TargetSelector.h
/// \brief Target chooser shared by the image and video pages.
#pragma once

#include "gui/AppController.h"

#include <QWidget>
#include <map>

class QButtonGroup;
class QComboBox;
class QLabel;
class QToolButton;

namespace lcs::gui {

/// Unsupported targets are disabled and explain why in their tooltip.
class TargetSelector : public QWidget {
    Q_OBJECT
public:
    TargetSelector(AppController& controller, CaptureMode mode, QWidget* parent = nullptr);

    [[nodiscard]] CaptureTarget target() const;

public slots:
    /// Re-reads monitors and windows.
    void refresh();

private:
    void updateDetails();

    AppController& controller_;
    CaptureMode mode_;
    QButtonGroup* group_;
    std::map<TargetKind, QToolButton*> buttons_;
    QLabel* detailLabel_;
    QComboBox* monitors_;
    QComboBox* windows_;
};

} // namespace lcs::gui
