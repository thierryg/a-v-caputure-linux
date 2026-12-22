// SPDX-License-Identifier: MIT
#include "encoding/image/ImageEncoder.h"

#include "encoding/image/Encoders.h"

#include <algorithm>
#include <string>

namespace lcs {

std::vector<ImageFormat> availableImageFormats() {
    return {
        ImageFormat::Png,  ImageFormat::Jpeg,
#ifdef LCS_HAVE_WEBP
        ImageFormat::WebP,
#endif
        ImageFormat::Bmp,  ImageFormat::Tiff,
#ifdef LCS_HAVE_AVIF
        ImageFormat::Avif,
#endif
    };
}

bool isAvailable(ImageFormat format) {
    const auto formats = availableImageFormats();
    return std::find(formats.begin(), formats.end(), format) != formats.end();
}

Result<std::unique_ptr<IImageEncoder>> createImageEncoder(ImageFormat format) {
    switch (format) {
    case ImageFormat::Png:
        return detail::makePngEncoder();
    case ImageFormat::Jpeg:
        return detail::makeJpegEncoder();
    case ImageFormat::Bmp:
        return detail::makeBmpEncoder();
    case ImageFormat::Tiff:
        return detail::makeTiffEncoder();
    case ImageFormat::WebP:
#ifdef LCS_HAVE_WEBP
        return detail::makeWebpEncoder();
#else
        break;
#endif
    case ImageFormat::Avif:
#ifdef LCS_HAVE_AVIF
        return detail::makeAvifEncoder();
#else
        break;
#endif
    }
    return Error(ErrorCode::UnsupportedFormat,
                 std::string(toString(format)) + " support is not compiled into this build");
}

Result<ByteBuffer> encodeImage(const Image& image, const ImageEncodingOptions& options) {
    if (const Status valid = options.validate(); !valid) {
        return valid.error();
    }
    if (image.empty()) {
        return Error(ErrorCode::InvalidArgument, "cannot encode an empty image");
    }
    auto encoder = createImageEncoder(options.format);
    if (!encoder) {
        return encoder.error();
    }
    if (image.format() == PixelFormat::RGBA) {
        return (*encoder)->encode(image, options);
    }
    Image rgba = image.clone();
    rgba.convertToRgba();
    return (*encoder)->encode(rgba, options);
}

namespace detail {

bool usesTransparency(const Image& rgba) {
    const std::uint8_t* p = rgba.data();
    const std::size_t bytes = rgba.stride() * static_cast<std::size_t>(rgba.size().height);
    for (std::size_t i = 3; i < bytes; i += kBytesPerPixel) {
        if (p[i] != 0xff) {
            return true;
        }
    }
    return false;
}

ByteBuffer toRgb(const Image& rgba) {
    const auto pixels =
        static_cast<std::size_t>(rgba.size().width) * static_cast<std::size_t>(rgba.size().height);
    ByteBuffer rgb(pixels * 3);
    const std::uint8_t* in = rgba.data();
    std::uint8_t* out = rgb.data();
    for (std::size_t i = 0; i < pixels; ++i, in += kBytesPerPixel, out += 3) {
        const unsigned alpha = in[3];
        for (int c = 0; c < 3; ++c) {
            out[c] =
                static_cast<std::uint8_t>((in[c] * alpha + 255U * (255U - alpha) + 127U) / 255U);
        }
    }
    return rgb;
}

} // namespace detail
} // namespace lcs
