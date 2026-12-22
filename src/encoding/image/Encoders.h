// SPDX-License-Identifier: MIT
/// \file Encoders.h
/// \brief Private constructors of the concrete image encoders.
#pragma once

#include "encoding/image/ImageEncoder.h"

namespace lcs::detail {

[[nodiscard]] std::unique_ptr<IImageEncoder> makePngEncoder();
[[nodiscard]] std::unique_ptr<IImageEncoder> makeJpegEncoder();
[[nodiscard]] std::unique_ptr<IImageEncoder> makeBmpEncoder();
[[nodiscard]] std::unique_ptr<IImageEncoder> makeTiffEncoder();
#ifdef LCS_HAVE_WEBP
[[nodiscard]] std::unique_ptr<IImageEncoder> makeWebpEncoder();
#endif
#ifdef LCS_HAVE_AVIF
[[nodiscard]] std::unique_ptr<IImageEncoder> makeAvifEncoder();
#endif

/// \return true if any pixel is not fully opaque.
[[nodiscard]] bool usesTransparency(const Image& rgba);
/// \return tightly packed RGB rows, compositing transparency over white.
[[nodiscard]] ByteBuffer toRgb(const Image& rgba);

} // namespace lcs::detail
