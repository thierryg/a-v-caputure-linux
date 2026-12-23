// SPDX-License-Identifier: MIT
#include "playback/PictureLoader.h"

#include "playback/StreamDecoder.h"

#ifdef LCS_HAVE_AVIF
#include <avif/avif.h>
#endif

namespace lcs {
namespace {

#ifdef LCS_HAVE_AVIF
/// FFmpeg reads AVIF only since version 5.1. Ignores the bounds.
Result<Image> loadAvif(const std::filesystem::path& file) {
    const CHandle<::avifDecoder, avifDecoderDestroy> decoder(avifDecoderCreate());
    const CHandle<::avifImage, avifImageDestroy> avif(avifImageCreateEmpty());
    if (!decoder || !avif) {
        return Error(ErrorCode::Internal, "libavif initialization failed");
    }
    avifResult result = avifDecoderReadFile(decoder.get(), avif.get(), file.c_str());
    if (result != AVIF_RESULT_OK) {
        return Error(ErrorCode::UnsupportedFormat,
                     std::string("libavif: ") + avifResultToString(result));
    }
    Image image({static_cast<int>(avif->width), static_cast<int>(avif->height)}, PixelFormat::RGBA);
    avifRGBImage rgb;
    avifRGBImageSetDefaults(&rgb, avif.get());
    rgb.format = AVIF_RGB_FORMAT_RGBA;
    rgb.depth = 8;
    rgb.pixels = image.data();
    rgb.rowBytes = static_cast<std::uint32_t>(image.stride());
    result = avifImageYUVToRGB(avif.get(), &rgb);
    if (result != AVIF_RESULT_OK) {
        return Error(ErrorCode::UnsupportedFormat,
                     std::string("libavif: ") + avifResultToString(result));
    }
    return image;
}
#endif

} // namespace

Result<Image> loadPicture(const std::filesystem::path& file, Size bounds) {
#ifdef LCS_HAVE_AVIF
    if (file.extension() == ".avif") {
        return loadAvif(file);
    }
#endif
    auto decoder = ffmpeg::StreamDecoder::open(file, AVMEDIA_TYPE_VIDEO);
    if (!decoder) {
        return decoder.error();
    }
    const ffmpeg::FramePtr frame(av_frame_alloc());
    if (!frame) {
        return Error(ErrorCode::Internal, "out of memory");
    }
    const auto decoded = decoder->next(*frame);
    if (!decoded) {
        return decoded.error();
    }
    if (!*decoded) {
        return Error(ErrorCode::UnsupportedFormat, "the file contains no picture");
    }
    return ffmpeg::PictureConverter().convert(*frame, bounds);
}

} // namespace lcs
