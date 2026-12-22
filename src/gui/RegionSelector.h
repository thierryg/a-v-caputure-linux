// SPDX-License-Identifier: MIT
/// \file RegionSelector.h
/// \brief Full-screen overlay that selects a region or a window on a frozen desktop image.
#pragma once

#include "domain/Capture.h"
#include "gui/RegionModel.h"

#include <QImage>
#include <QObject>
#include <memory>
#include <vector>

namespace lcs::gui {

class SelectorOverlay;

/// Works on a screenshot instead of the live desktop. It therefore needs neither
/// transparency nor any capture backend, and what the user sees is what is saved.
class RegionSelector : public QObject {
    Q_OBJECT
public:
    /// \param desktop image showing \p bounds. \param monitors layout inside \p bounds.
    RegionSelector(QImage desktop, Rect bounds, std::vector<MonitorInfo> monitors,
                   RegionModel::Mode mode, std::vector<Rect> candidates, QObject* parent = nullptr);
    ~RegionSelector() override;

    void show();

    [[nodiscard]] RegionModel& model() { return model_; }
    [[nodiscard]] const QImage& image() const { return desktop_; }

    // Called by the overlays.
    void refresh();
    void setDragging(bool dragging) { dragging_ = dragging; }
    [[nodiscard]] bool dragging() const { return dragging_; }
    void confirm();
    void cancel();

signals:
    /// \p area in image pixels. \p candidate is the picked index, or -1.
    void selected(const lcs::Rect& area, int candidate);
    void cancelled();

private:
    void finish();

    QImage desktop_;
    Rect bounds_;
    std::vector<MonitorInfo> monitors_;
    RegionModel model_;
    std::vector<std::unique_ptr<SelectorOverlay>> overlays_;
    bool dragging_ = false;
    bool done_ = false;
};

} // namespace lcs::gui
