// SPDX-License-Identifier: MIT
/// \file Geometry.h
/// \brief Integer geometry in physical pixels of the virtual desktop.
///
/// Origins may be negative: a monitor placed left of or above the primary one
/// legitimately has negative coordinates on some systems.
#pragma once

#include <algorithm>
#include <cmath>
#include <string>

namespace lcs {

struct Point {
    int x = 0;
    int y = 0;
    bool operator==(const Point&) const = default;
};

struct Size {
    int width = 0;
    int height = 0;
    bool operator==(const Size&) const = default;
    [[nodiscard]] constexpr bool empty() const noexcept { return width <= 0 || height <= 0; }
};

struct Rect {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
    bool operator==(const Rect&) const = default;

    [[nodiscard]] constexpr bool empty() const noexcept { return width <= 0 || height <= 0; }
    [[nodiscard]] constexpr int right() const noexcept { return x + width; }
    [[nodiscard]] constexpr int bottom() const noexcept { return y + height; }
    [[nodiscard]] constexpr Size size() const noexcept { return {width, height}; }

    [[nodiscard]] constexpr bool contains(Point p) const noexcept {
        return p.x >= x && p.x < right() && p.y >= y && p.y < bottom();
    }
    [[nodiscard]] constexpr Rect translated(int dx, int dy) const noexcept {
        return {x + dx, y + dy, width, height};
    }
    /// \return the overlap of both rectangles, or an empty rectangle.
    [[nodiscard]] constexpr Rect intersected(const Rect& other) const noexcept {
        const int left = std::max(x, other.x);
        const int top = std::max(y, other.y);
        const int w = std::min(right(), other.right()) - left;
        const int h = std::min(bottom(), other.bottom()) - top;
        return w > 0 && h > 0 ? Rect{left, top, w, h} : Rect{};
    }
    /// \return the bounding box of both rectangles; empty operands are ignored.
    [[nodiscard]] constexpr Rect united(const Rect& other) const noexcept {
        if (empty()) {
            return other;
        }
        if (other.empty()) {
            return *this;
        }
        const int left = std::min(x, other.x);
        const int top = std::min(y, other.y);
        return {left, top, std::max(right(), other.right()) - left,
                std::max(bottom(), other.bottom()) - top};
    }
};

/// Chroma-subsampled codecs require even dimensions; at most one row/column is dropped.
[[nodiscard]] constexpr Size evenSize(Size size) noexcept {
    return {size.width & ~1, size.height & ~1};
}

/// Maps \p area from the coordinate space of \p from to that of \p to, rounding the
/// edges (not the size) so that adjacent areas stay adjacent. Clipped to \p to.
[[nodiscard]] inline Rect mapRect(const Rect& area, const Rect& from, const Rect& to) {
    if (from.empty() || to.empty()) {
        return {};
    }
    const double sx = static_cast<double>(to.width) / from.width;
    const double sy = static_cast<double>(to.height) / from.height;
    const auto mapX = [&](int x) {
        return to.x + static_cast<int>(std::lround((x - from.x) * sx));
    };
    const auto mapY = [&](int y) {
        return to.y + static_cast<int>(std::lround((y - from.y) * sy));
    };
    const int left = mapX(area.x);
    const int top = mapY(area.y);
    return Rect{left, top, mapX(area.right()) - left, mapY(area.bottom()) - top}.intersected(to);
}

[[nodiscard]] inline std::string toString(const Rect& r) {
    return std::to_string(r.width) + "x" + std::to_string(r.height) + (r.x < 0 ? "" : "+") +
           std::to_string(r.x) + (r.y < 0 ? "" : "+") + std::to_string(r.y);
}

} // namespace lcs
