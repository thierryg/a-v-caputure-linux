// SPDX-License-Identifier: MIT
#include "core/Handle.h"
#include "encoding/image/Encoders.h"

#include <algorithm>
#include <avif/avif.h>
#include <thread>

namespace lcs::detail {
namespace {

class AvifEncoder final : public IImageEncoder {
public:
    Result<ByteBuffer> encode(const Image& image,
                              const ImageEncodingOptions& options) const override {
        constexpr int kDepth = 8;
        const CHandle<avifImage, avifImageDestroy> avif(avifImageCreate(
            image.size().width, image.size().height, kDepth,
            options.avifQuality >= 90 ? AVIF_PIXEL_FORMAT_YUV444 : AVIF_PIXEL_FORMAT_YUV420));
        const CHandle<::avifEncoder, avifEncoderDestroy> encoder(avifEncoderCreate());
        if (!avif || !encoder) {
            return Error(ErrorCode::EncoderInitFailed, "libavif initialization failed");
        }
        avif->colorPrimaries = AVIF_COLOR_PRIMARIES_BT709;
        avif->transferCharacteristics = AVIF_TRANSFER_CHARACTERISTICS_SRGB;
        avif->matrixCoefficients = AVIF_MATRIX_COEFFICIENTS_BT601;

        avifRGBImage rgb;
        avifRGBImageSetDefaults(&rgb, avif.get());
        rgb.format = AVIF_RGB_FORMAT_RGBA;
        rgb.ignoreAlpha = usesTransparency(image) ? AVIF_FALSE : AVIF_TRUE;
        rgb.pixels = const_cast<std::uint8_t*>(image.data()); // Read-only use by libavif.
        rgb.rowBytes = static_cast<std::uint32_t>(image.stride());
        if (const avifResult r = avifImageRGBToYUV(avif.get(), &rgb); r != AVIF_RESULT_OK) {
            return Error(ErrorCode::EncodingFailed,
                         std::string("libavif: ") + avifResultToString(r));
        }

        const int quantizer = AVIF_QUANTIZER_WORST_QUALITY * (100 - options.avifQuality) / 100;
        encoder->minQuantizer = std::max(0, quantizer - 5);
        encoder->maxQuantizer = std::min<int>(AVIF_QUANTIZER_WORST_QUALITY, quantizer + 5);
        encoder->speed = options.avifSpeed;
        encoder->maxThreads = static_cast<int>(std::max(1U, std::thread::hardware_concurrency()));

        avifRWData output = AVIF_DATA_EMPTY;
        const avifResult result = avifEncoderWrite(encoder.get(), avif.get(), &output);
        ByteBuffer bytes(output.data, output.data + output.size);
        avifRWDataFree(&output);
        if (result != AVIF_RESULT_OK) {
            return Error(ErrorCode::EncodingFailed,
                         std::string("libavif: ") + avifResultToString(result));
        }
        return bytes;
    }
};

} // namespace

std::unique_ptr<IImageEncoder> makeAvifEncoder() {
    return std::make_unique<AvifEncoder>();
}

} // namespace lcs::detail
