// SPDX-License-Identifier: MIT
/// \file Image.h
/// \brief Raw image containers shared by capture and encoding.
#pragma once

#include "core/Result.h"
#include "domain/Geometry.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace lcs {

/// Packed 32-bit formats, named by byte order in memory. "x" bytes are undefined.
enum class PixelFormat { BGRx, BGRA, RGBx, RGBA };

inline constexpr int kBytesPerPixel = 4;

[[nodiscard]] constexpr bool hasAlpha(PixelFormat f) noexcept {
    return f == PixelFormat::BGRA || f == PixelFormat::RGBA;
}
[[nodiscard]] constexpr bool isBgr(PixelFormat f) noexcept {
    return f == PixelFormat::BGRx || f == PixelFormat::BGRA;
}

using Clock = std::chrono::steady_clock;

/// Non-owning view of a frame. Valid only for the duration of the call that receives it.
struct FrameView {
    const std::uint8_t* data = nullptr;
    Size size;
    std::size_t stride = 0;
    PixelFormat format = PixelFormat::BGRx;
    Clock::time_point timestamp{};

    [[nodiscard]] const std::uint8_t* row(int y) const noexcept {
        return data + static_cast<std::size_t>(y) * stride;
    }
    /// \pre \p area lies inside the frame.
    [[nodiscard]] FrameView cropped(const Rect& area) const noexcept;
};

/// Writable, non-owning pixel buffer on which overlays are drawn in place.
struct Canvas {
    std::uint8_t* data = nullptr;
    Size size;
    std::size_t stride = 0;
    PixelFormat format = PixelFormat::BGRx;
};

/// Alpha-blends a premultiplied ARGB32 (native-endian words) sprite, clipped to the canvas.
void blendPremultiplied(const Canvas& canvas, const std::uint32_t* sprite, Size spriteSize,
                        Point topLeft);

/// Draws a ring, used for mouse click visualization.
void drawRing(const Canvas& canvas, Point center, int radius, int thickness, std::uint8_t r,
              std::uint8_t g, std::uint8_t b);

/// Orientation of a buffer relative to the upright picture, as in wl_output.transform.
enum class Transform {
    Normal,
    Rotated90,
    Rotated180,
    Rotated270,
    Flipped,
    Flipped90,
    Flipped180,
    Flipped270
};

/// Size of the upright picture for a buffer of \p buffer pixels.
[[nodiscard]] Size uprightSize(Size buffer, Transform transform) noexcept;

/// Copies the part of \p source that falls on \p canvas. The upright picture of
/// \p source covers \p placement, in canvas pixels; nearest-neighbor scaling applies
/// when the sizes differ. Formats are converted, and "x" bytes become opaque.
void blit(const Canvas& canvas, const FrameView& source, Transform transform,
          const Rect& placement);

/// Owning, tightly packed image. Movable; copies are explicit through clone().
class Image {
public:
    Image() = default;
    Image(Size size, PixelFormat format);

    Image(Image&&) noexcept = default;
    Image& operator=(Image&&) noexcept = default;
    Image(const Image&) = delete;
    Image& operator=(const Image&) = delete;

    [[nodiscard]] static Image fromView(const FrameView& view);
    [[nodiscard]] Image clone() const { return fromView(view()); }

    [[nodiscard]] bool empty() const noexcept { return pixels_.empty(); }
    [[nodiscard]] Size size() const noexcept { return size_; }
    [[nodiscard]] PixelFormat format() const noexcept { return format_; }
    [[nodiscard]] std::size_t stride() const noexcept {
        return static_cast<std::size_t>(size_.width) * kBytesPerPixel;
    }
    [[nodiscard]] std::uint8_t* data() noexcept { return pixels_.data(); }
    [[nodiscard]] const std::uint8_t* data() const noexcept { return pixels_.data(); }
    [[nodiscard]] FrameView view() const noexcept;

    /// Reallocates only when the geometry changes, then copies \p view.
    void assign(const FrameView& view);

    /// Extracts \p area; fails when it does not intersect the image.
    [[nodiscard]] Result<Image> cropped(const Rect& area) const;

    /// Converts in place to RGBA. Undefined "x" bytes become opaque.
    void convertToRgba();

    /// Converts premultiplied color channels to straight alpha, as image files expect.
    void unpremultiply();

    [[nodiscard]] Canvas canvas() noexcept { return {pixels_.data(), size_, stride(), format_}; }

private:
    Size size_;
    PixelFormat format_ = PixelFormat::RGBA;
    std::vector<std::uint8_t> pixels_;
};

} // namespace lcs
