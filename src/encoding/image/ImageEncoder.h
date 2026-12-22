// SPDX-License-Identifier: MIT
/// \file ImageEncoder.h
/// \brief Still-image encoding (Strategy pattern) and its factory.
#pragma once

#include "core/Result.h"
#include "domain/Image.h"
#include "domain/MediaFormats.h"

#include <cstdint>
#include <memory>
#include <vector>

namespace lcs {

using ByteBuffer = std::vector<std::uint8_t>;

/// Encodes one image to memory. Implementations are stateless and reentrant.
class IImageEncoder {
public:
    virtual ~IImageEncoder() = default;
    /// \param image must be in PixelFormat::RGBA.
    [[nodiscard]] virtual Result<ByteBuffer> encode(const Image& image,
                                                    const ImageEncodingOptions& options) const = 0;
};

/// \return the formats compiled into this build, in display order.
[[nodiscard]] std::vector<ImageFormat> availableImageFormats();
[[nodiscard]] bool isAvailable(ImageFormat format);

/// Factory method: \return an encoder, or UnsupportedFormat.
[[nodiscard]] Result<std::unique_ptr<IImageEncoder>> createImageEncoder(ImageFormat format);

/// Facade: validates \p options, converts the pixels, and encodes.
[[nodiscard]] Result<ByteBuffer> encodeImage(const Image& image,
                                             const ImageEncodingOptions& options);

} // namespace lcs
