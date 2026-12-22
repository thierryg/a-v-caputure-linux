// SPDX-License-Identifier: MIT
/// \file RegionModel.h
/// \brief Selection logic without any widget, in image pixels.
#pragma once

#include "domain/Geometry.h"

#include <cstddef>
#include <optional>
#include <utility>
#include <vector>

namespace lcs::gui {

/// Rubber-band selection with eight resize handles, or picking among candidates.
class RegionModel {
public:
    enum class Mode { Region, Pick };
    enum class Handle {
        None,
        Create,
        Move,
        Left,
        Right,
        Top,
        Bottom,
        TopLeft,
        TopRight,
        BottomLeft,
        BottomRight
    };

    /// \param candidates areas selectable in Pick mode, topmost first.
    RegionModel(Rect bounds, Mode mode, std::vector<Rect> candidates = {})
        : bounds_(bounds), mode_(mode), candidates_(std::move(candidates)) {}

    /// \param tolerance grab distance around the edges, in image pixels.
    void press(Point p, int tolerance);
    void move(Point p);
    void release();
    /// Moves the selection, or grows its right/bottom edge when \p resize is set.
    void nudge(int dx, int dy, bool resize);

    [[nodiscard]] Handle handleAt(Point p, int tolerance) const;
    [[nodiscard]] Rect selection() const { return selection_; }
    [[nodiscard]] std::optional<std::size_t> picked() const { return picked_; }
    [[nodiscard]] Mode mode() const { return mode_; }
    [[nodiscard]] bool dragging() const { return active_ != Handle::None; }
    [[nodiscard]] bool canConfirm() const { return !selection_.empty(); }

private:
    Rect bounds_;
    Mode mode_;
    std::vector<Rect> candidates_;
    Rect selection_;
    Rect initial_;
    Point anchor_;
    Handle active_ = Handle::None;
    std::optional<std::size_t> picked_;
};

} // namespace lcs::gui
