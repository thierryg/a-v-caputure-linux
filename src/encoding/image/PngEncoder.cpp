// SPDX-License-Identifier: MIT
#include "core/ProjectInfo.h"
#include "encoding/image/Encoders.h"

#include <array>
#include <csetjmp>
#include <ctime>
#include <png.h>
#include <zlib.h>

namespace lcs::detail {
namespace {

int zlibStrategy(PngStrategy strategy) {
    switch (strategy) {
    case PngStrategy::Default:
        return Z_DEFAULT_STRATEGY;
    case PngStrategy::Filtered:
        return Z_FILTERED;
    case PngStrategy::HuffmanOnly:
        return Z_HUFFMAN_ONLY;
    case PngStrategy::Rle:
        return Z_RLE;
    }
    return Z_DEFAULT_STRATEGY;
}

struct PngContext {
    ByteBuffer output;
    std::string message;
};

void onError(png_structp png, png_const_charp message) {
    static_cast<PngContext*>(png_get_error_ptr(png))->message = message;
    png_longjmp(png, 1);
}
void onWarning(png_structp, png_const_charp) {}
void onWrite(png_structp png, png_bytep data, png_size_t size) {
    auto* context = static_cast<PngContext*>(png_get_io_ptr(png));
    context->output.insert(context->output.end(), data, data + size);
}
void onFlush(png_structp) {}

/// The setjmp() frame contains only trivially destructible locals, as C++ requires.
bool writePng(png_structp png, png_infop info, const Image& image,
              const ImageEncodingOptions& options, bool alpha) {
    if (setjmp(png_jmpbuf(png)) != 0) {
        return false;
    }
    png_set_IHDR(png, info, static_cast<png_uint_32>(image.size().width),
                 static_cast<png_uint_32>(image.size().height), 8,
                 alpha ? PNG_COLOR_TYPE_RGB_ALPHA : PNG_COLOR_TYPE_RGB, PNG_INTERLACE_NONE,
                 PNG_COMPRESSION_TYPE_DEFAULT, PNG_FILTER_TYPE_DEFAULT);
    png_set_compression_level(png, options.pngCompression);
    png_set_compression_strategy(png, zlibStrategy(options.pngStrategy));
    png_set_sRGB(png, info, PNG_sRGB_INTENT_PERCEPTUAL);
    if (options.embedMetadata) {
        char key[] = "Software";
        char value[sizeof project::kName];
        std::copy(std::begin(project::kName), std::end(project::kName), value);
        png_text text{};
        text.compression = PNG_TEXT_COMPRESSION_NONE;
        text.key = key;
        text.text = value;
        png_set_text(png, info, &text, 1);
        png_time stamp{};
        png_convert_from_time_t(&stamp, std::time(nullptr));
        png_set_tIME(png, info, &stamp);
    }
    png_write_info(png, info);
    if (!alpha) {
        png_set_filler(png, 0, PNG_FILLER_AFTER); // Strip the opaque fourth byte.
    }
    for (int y = 0; y < image.size().height; ++y) {
        png_write_row(png, image.view().row(y));
    }
    png_write_end(png, info);
    return true;
}

class PngEncoder final : public IImageEncoder {
public:
    Result<ByteBuffer> encode(const Image& image,
                              const ImageEncodingOptions& options) const override {
        PngContext context;
        png_structp png =
            png_create_write_struct(PNG_LIBPNG_VER_STRING, &context, onError, onWarning);
        png_infop info = png ? png_create_info_struct(png) : nullptr;
        if (!info) {
            png_destroy_write_struct(&png, nullptr);
            return Error(ErrorCode::EncoderInitFailed, "libpng initialization failed");
        }
        png_set_write_fn(png, &context, onWrite, onFlush);
        const bool written = writePng(png, info, image, options, usesTransparency(image));
        png_destroy_write_struct(&png, &info);
        if (!written) {
            return Error(ErrorCode::EncodingFailed, "libpng: " + context.message);
        }
        return std::move(context.output);
    }
};

} // namespace

std::unique_ptr<IImageEncoder> makePngEncoder() {
    return std::make_unique<PngEncoder>();
}

} // namespace lcs::detail
