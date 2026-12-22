// SPDX-License-Identifier: MIT
#include "encoding/image/Encoders.h"

#include <webp/encode.h>

namespace lcs::detail {
namespace {

struct PictureGuard {
    WebPPicture& picture;
    ~PictureGuard() { WebPPictureFree(&picture); }
};
struct WriterGuard {
    WebPMemoryWriter& writer;
    ~WriterGuard() { WebPMemoryWriterClear(&writer); }
};

class WebpEncoder final : public IImageEncoder {
public:
    Result<ByteBuffer> encode(const Image& image,
                              const ImageEncodingOptions& options) const override {
        if (image.size().width > WEBP_MAX_DIMENSION || image.size().height > WEBP_MAX_DIMENSION) {
            return Error(ErrorCode::UnsupportedFormat,
                         "WebP images are limited to 16383 pixels per side");
        }
        WebPConfig config;
        WebPPicture picture;
        if (!WebPConfigInit(&config) || !WebPPictureInit(&picture)) {
            return Error(ErrorCode::EncoderInitFailed, "libwebp ABI mismatch");
        }
        config.quality = static_cast<float>(options.webpQuality);
        config.lossless = options.webpLossless ? 1 : 0;
        config.method = options.webpEffort;
        config.thread_level = 1;
        if (!WebPValidateConfig(&config)) {
            return Error(ErrorCode::InvalidArgument, "libwebp rejected the encoding parameters");
        }
        picture.use_argb = config.lossless;
        picture.width = image.size().width;
        picture.height = image.size().height;
        WebPMemoryWriter writer;
        WebPMemoryWriterInit(&writer);
        const WriterGuard writerGuard{writer};
        const PictureGuard pictureGuard{picture};
        picture.writer = WebPMemoryWrite;
        picture.custom_ptr = &writer;
        if (!WebPPictureImportRGBA(&picture, image.data(), static_cast<int>(image.stride())) ||
            !WebPEncode(&config, &picture)) {
            return Error(ErrorCode::EncodingFailed,
                         "libwebp error " + std::to_string(picture.error_code));
        }
        return ByteBuffer(writer.mem, writer.mem + writer.size);
    }
};

} // namespace

std::unique_ptr<IImageEncoder> makeWebpEncoder() {
    return std::make_unique<WebpEncoder>();
}

} // namespace lcs::detail
