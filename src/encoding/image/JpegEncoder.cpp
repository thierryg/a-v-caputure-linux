// SPDX-License-Identifier: MIT
#include "core/ProjectInfo.h"
#include "encoding/image/Encoders.h"

#include <array>
#include <csetjmp>
#include <cstdio>
#include <cstdlib>
// jpeglib.h requires FILE and size_t to be declared first.
#include <jpeglib.h>

namespace lcs::detail {
namespace {

struct JpegErrorManager {
    jpeg_error_mgr base; // Must stay first: libjpeg hands back a pointer to it.
    std::jmp_buf jump;
    std::array<char, JMSG_LENGTH_MAX> message;
};

[[noreturn]] void onError(j_common_ptr info) {
    auto* manager = reinterpret_cast<JpegErrorManager*>(info->err);
    info->err->format_message(info, manager->message.data());
    std::longjmp(manager->jump, 1);
}

void applySubsampling(jpeg_compress_struct& info, ChromaSubsampling mode) {
    info.comp_info[0].h_samp_factor = mode == ChromaSubsampling::Yuv444 ? 1 : 2;
    info.comp_info[0].v_samp_factor = mode == ChromaSubsampling::Yuv420 ? 2 : 1;
    for (int c = 1; c < 3; ++c) {
        info.comp_info[c].h_samp_factor = 1;
        info.comp_info[c].v_samp_factor = 1;
    }
}

/// Output memory is owned by the caller so that nothing leaks across longjmp().
bool writeJpeg(jpeg_compress_struct& info, JpegErrorManager& errors, const std::uint8_t* rgb,
               Size size, const ImageEncodingOptions& options, unsigned char** out,
               unsigned long* outSize) {
    if (setjmp(errors.jump) != 0) {
        return false;
    }
    jpeg_create_compress(&info);
    jpeg_mem_dest(&info, out, outSize);
    info.image_width = static_cast<JDIMENSION>(size.width);
    info.image_height = static_cast<JDIMENSION>(size.height);
    info.input_components = 3;
    info.in_color_space = JCS_RGB;
    jpeg_set_defaults(&info);
    jpeg_set_quality(&info, options.jpegQuality, TRUE);
    applySubsampling(info, options.jpegSubsampling);
    if (options.jpegProgressive) {
        jpeg_simple_progression(&info);
    }
    jpeg_start_compress(&info, TRUE);
    if (options.embedMetadata) {
        jpeg_write_marker(&info, JPEG_COM, reinterpret_cast<const JOCTET*>(project::kName),
                          sizeof project::kName - 1);
    }
    const std::size_t stride = static_cast<std::size_t>(size.width) * 3;
    while (info.next_scanline < info.image_height) {
        auto* row = const_cast<JSAMPROW>(rgb + info.next_scanline * stride);
        jpeg_write_scanlines(&info, &row, 1);
    }
    jpeg_finish_compress(&info);
    return true;
}

class JpegEncoder final : public IImageEncoder {
public:
    Result<ByteBuffer> encode(const Image& image,
                              const ImageEncodingOptions& options) const override {
        if (image.size().width > JPEG_MAX_DIMENSION || image.size().height > JPEG_MAX_DIMENSION) {
            return Error(ErrorCode::UnsupportedFormat, "the image exceeds JPEG dimension limits");
        }
        const ByteBuffer rgb = toRgb(image);
        jpeg_compress_struct info{};
        JpegErrorManager errors{};
        info.err = jpeg_std_error(&errors.base);
        errors.base.error_exit = onError;
        unsigned char* data = nullptr;
        unsigned long size = 0;
        const bool written =
            writeJpeg(info, errors, rgb.data(), image.size(), options, &data, &size);
        jpeg_destroy_compress(&info);
        const std::unique_ptr<unsigned char, decltype(&std::free)> guard(data, &std::free);
        if (!written) {
            return Error(ErrorCode::EncodingFailed,
                         std::string("libjpeg: ") + errors.message.data());
        }
        return ByteBuffer(data, data + size);
    }
};

} // namespace

std::unique_ptr<IImageEncoder> makeJpegEncoder() {
    return std::make_unique<JpegEncoder>();
}

} // namespace lcs::detail
