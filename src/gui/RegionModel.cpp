// SPDX-License-Identifier: MIT
#include "gui/RegionModel.h"

#include <cstdlib>

namespace lcs::gui {
namespace {

Rect fromCorners(int x1, int y1, int x2, int y2) {
    return {std::min(x1, x2), std::min(y1, y2), std::abs(x2 - x1), std::abs(y2 - y1)};
}

} // namespace

RegionModel::Handle RegionModel::handleAt(Point p, int tolerance) const {
    if (mode_ == Mode::Pick || selection_.empty()) {
        return Handle::Create;
    }
    const Rect& s = selection_;
    const Rect outer{s.x - tolerance, s.y - tolerance, s.width + 2 * tolerance,
                     s.height + 2 * tolerance};
    if (!outer.contains(p)) {
        return Handle::Create;
    }
    const bool left = std::abs(p.x - s.x) <= tolerance;
    const bool right = std::abs(p.x - s.right()) <= tolerance;
    const bool top = std::abs(p.y - s.y) <= tolerance;
    const bool bottom = std::abs(p.y - s.bottom()) <= tolerance;
    if (top && left)
        return Handle::TopLeft;
    if (top && right)
        return Handle::TopRight;
    if (bottom && left)
        return Handle::BottomLeft;
    if (bottom && right)
        return Handle::BottomRight;
    if (left)
        return Handle::Left;
    if (right)
        return Handle::Right;
    if (top)
        return Handle::Top;
    if (bottom)
        return Handle::Bottom;
    return Handle::Move;
}

void RegionModel::press(Point p, int tolerance) {
    if (mode_ == Mode::Pick) {
        move(p);
        return;
    }
    active_ = handleAt(p, tolerance);
    anchor_ = p;
    if (active_ == Handle::Create) {
        selection_ = {};
    }
    initial_ = selection_;
}

void RegionModel::move(Point p) {
    if (mode_ == Mode::Pick) {
        picked_.reset();
        selection_ = {};
        for (std::size_t i = 0; i < candidates_.size(); ++i) {
            if (candidates_[i].contains(p)) {
                picked_ = i;
                selection_ = candidates_[i].intersected(bounds_);
                break;
            }
        }
        return;
    }
    if (active_ == Handle::None) {
        return;
    }
    // The far edge is exclusive, so a pointer on the last pixel selects it.
    p.x = std::clamp(p.x, bounds_.x, bounds_.right());
    p.y = std::clamp(p.y, bounds_.y, bounds_.bottom());
    int left = initial_.x;
    int top = initial_.y;
    int right = initial_.right();
    int bottom = initial_.bottom();
    switch (active_) {
    case Handle::Create:
        selection_ = fromCorners(anchor_.x, anchor_.y, p.x, p.y);
        return;
    case Handle::Move:
        selection_.x =
            std::clamp(initial_.x + p.x - anchor_.x, bounds_.x, bounds_.right() - initial_.width);
        selection_.y =
            std::clamp(initial_.y + p.y - anchor_.y, bounds_.y, bounds_.bottom() - initial_.height);
        return;
    case Handle::Left:
        left = p.x;
        break;
    case Handle::Right:
        right = p.x;
        break;
    case Handle::Top:
        top = p.y;
        break;
    case Handle::Bottom:
        bottom = p.y;
        break;
    case Handle::TopLeft:
        left = p.x;
        top = p.y;
        break;
    case Handle::TopRight:
        right = p.x;
        top = p.y;
        break;
    case Handle::BottomLeft:
        left = p.x;
        bottom = p.y;
        break;
    case Handle::BottomRight:
        right = p.x;
        bottom = p.y;
        break;
    case Handle::None:
        return;
    }
    selection_ = fromCorners(left, top, right, bottom);
}

void RegionModel::release() {
    active_ = Handle::None;
}

void RegionModel::nudge(int dx, int dy, bool resize) {
    if (selection_.empty() || mode_ == Mode::Pick) {
        return;
    }
    if (resize) {
        selection_.width = std::clamp(selection_.width + dx, 1, bounds_.right() - selection_.x);
        selection_.height = std::clamp(selection_.height + dy, 1, bounds_.bottom() - selection_.y);
    } else {
        selection_.x = std::clamp(selection_.x + dx, bounds_.x, bounds_.right() - selection_.width);
        selection_.y =
            std::clamp(selection_.y + dy, bounds_.y, bounds_.bottom() - selection_.height);
    }
}

} // namespace lcs::gui
