// SPDX-License-Identifier: MIT
#include "domain/Image.h"

#include <cstring>

namespace lcs {

FrameView FrameView::cropped(const Rect& area) const noexcept {
    FrameView out = *this;
    out.data = row(area.y) + static_cast<std::size_t>(area.x) * kBytesPerPixel;
    out.size = area.size();
    return out;
}

Image::Image(Size size, PixelFormat format) : size_(size), format_(format) {
    if (!size.empty()) {
        pixels_.resize(stride() * static_cast<std::size_t>(size.height));
    }
}

Image Image::fromView(const FrameView& view) {
    Image image;
    image.assign(view);
    return image;
}

FrameView Image::view() const noexcept {
    return {pixels_.data(), size_, stride(), format_, Clock::time_point{}};
}

void Image::assign(const FrameView& view) {
    size_ = view.size;
    format_ = view.format;
    if (view.size.empty()) {
        pixels_.clear();
        return;
    }
    const std::size_t rowBytes = stride();
    pixels_.resize(rowBytes * static_cast<std::size_t>(size_.height));
    if (view.stride == rowBytes) {
        std::memcpy(pixels_.data(), view.data, pixels_.size());
        return;
    }
    for (int y = 0; y < size_.height; ++y) {
        std::memcpy(pixels_.data() + static_cast<std::size_t>(y) * rowBytes, view.row(y), rowBytes);
    }
}

Result<Image> Image::cropped(const Rect& area) const {
    const Rect visible = area.intersected({0, 0, size_.width, size_.height});
    if (visible.empty()) {
        return Error(ErrorCode::InvalidArgument,
                     "crop area " + toString(area) + " is outside the captured image");
    }
    return fromView(view().cropped(visible));
}

void Image::convertToRgba() {
    const bool swap = isBgr(format_);
    const bool opaque = !hasAlpha(format_);
    if (swap || opaque) {
        for (std::size_t i = 0; i + 3 < pixels_.size(); i += kBytesPerPixel) {
            if (swap) {
                std::swap(pixels_[i], pixels_[i + 2]);
            }
            if (opaque) {
                pixels_[i + 3] = 0xff;
            }
        }
    }
    format_ = PixelFormat::RGBA;
}

void Image::unpremultiply() {
    if (!hasAlpha(format_)) {
        return;
    }
    for (std::size_t i = 0; i + 3 < pixels_.size(); i += kBytesPerPixel) {
        const unsigned alpha = pixels_[i + 3];
        if (alpha == 0 || alpha == 0xff) {
            continue;
        }
        for (std::size_t c = i; c < i + 3; ++c) {
            pixels_[c] = static_cast<std::uint8_t>(std::min(255U, (pixels_[c] * 255U) / alpha));
        }
    }
}

Size uprightSize(Size buffer, Transform transform) noexcept {
    const bool swapped = transform == Transform::Rotated90 || transform == Transform::Rotated270 ||
                         transform == Transform::Flipped90 || transform == Transform::Flipped270;
    return swapped ? Size{buffer.height, buffer.width} : buffer;
}

void blit(const Canvas& canvas, const FrameView& source, Transform transform,
          const Rect& placement) {
    const Rect target = placement.intersected({0, 0, canvas.size.width, canvas.size.height});
    const Size upright = uprightSize(source.size, transform);
    if (target.empty() || upright.empty()) {
        return;
    }
    const int lastX = source.size.width - 1;
    const int lastY = source.size.height - 1;
    const bool swapChannels = isBgr(canvas.format) != isBgr(source.format);
    const bool opaque = !hasAlpha(source.format);
    for (int y = target.y; y < target.bottom(); ++y) {
        const int uy =
            static_cast<int>(std::int64_t{y - placement.y} * upright.height / placement.height);
        std::uint8_t* out = canvas.data + static_cast<std::size_t>(y) * canvas.stride +
                            static_cast<std::size_t>(target.x) * kBytesPerPixel;
        for (int x = target.x; x < target.right(); ++x, out += kBytesPerPixel) {
            const int ux =
                static_cast<int>(std::int64_t{x - placement.x} * upright.width / placement.width);
            Point p{ux, uy};
            // Position in the buffer of the upright pixel (ux, uy).
            switch (transform) {
            case Transform::Normal:
                break;
            case Transform::Rotated90:
                p = {lastX - uy, ux};
                break;
            case Transform::Rotated180:
                p = {lastX - ux, lastY - uy};
                break;
            case Transform::Rotated270:
                p = {uy, lastY - ux};
                break;
            case Transform::Flipped:
                p = {lastX - ux, uy};
                break;
            case Transform::Flipped90:
                p = {uy, ux};
                break;
            case Transform::Flipped180:
                p = {ux, lastY - uy};
                break;
            case Transform::Flipped270:
                p = {lastX - uy, lastY - ux};
                break;
            }
            const std::uint8_t* in =
                source.row(p.y) + static_cast<std::size_t>(p.x) * kBytesPerPixel;
            out[0] = in[swapChannels ? 2 : 0];
            out[1] = in[1];
            out[2] = in[swapChannels ? 0 : 2];
            out[3] = opaque ? 0xff : in[3];
        }
    }
}

void blendPremultiplied(const Canvas& canvas, const std::uint32_t* sprite, Size spriteSize,
                        Point topLeft) {
    const Rect target = Rect{topLeft.x, topLeft.y, spriteSize.width, spriteSize.height}.intersected(
        {0, 0, canvas.size.width, canvas.size.height});
    const int redOffset = isBgr(canvas.format) ? 2 : 0;
    for (int y = target.y; y < target.bottom(); ++y) {
        std::uint8_t* out = canvas.data + static_cast<std::size_t>(y) * canvas.stride +
                            static_cast<std::size_t>(target.x) * kBytesPerPixel;
        const std::uint32_t* in = sprite +
                                  static_cast<std::ptrdiff_t>(y - topLeft.y) * spriteSize.width +
                                  (target.x - topLeft.x);
        for (int x = target.x; x < target.right(); ++x, ++in, out += kBytesPerPixel) {
            const std::uint32_t argb = *in;
            const std::uint32_t inverse = 255 - (argb >> 24);
            const auto blend = [inverse](std::uint8_t below, std::uint32_t above) {
                return static_cast<std::uint8_t>(
                    std::min<std::uint32_t>(255, above + (below * inverse + 127) / 255));
            };
            out[redOffset] = blend(out[redOffset], (argb >> 16) & 0xff);
            out[1] = blend(out[1], (argb >> 8) & 0xff);
            out[2 - redOffset] = blend(out[2 - redOffset], argb & 0xff);
        }
    }
}

void drawRing(const Canvas& canvas, Point center, int radius, int thickness, std::uint8_t r,
              std::uint8_t g, std::uint8_t b) {
    const Rect box =
        Rect{center.x - radius, center.y - radius, 2 * radius + 1, 2 * radius + 1}.intersected(
            {0, 0, canvas.size.width, canvas.size.height});
    const int inner = std::max(0, radius - thickness);
    const int redOffset = isBgr(canvas.format) ? 2 : 0;
    for (int y = box.y; y < box.bottom(); ++y) {
        for (int x = box.x; x < box.right(); ++x) {
            const int dx = x - center.x;
            const int dy = y - center.y;
            const int distance = dx * dx + dy * dy;
            if (distance <= radius * radius && distance >= inner * inner) {
                std::uint8_t* p = canvas.data + static_cast<std::size_t>(y) * canvas.stride +
                                  static_cast<std::size_t>(x) * kBytesPerPixel;
                p[redOffset] = r;
                p[1] = g;
                p[2 - redOffset] = b;
            }
        }
    }
}

} // namespace lcs
