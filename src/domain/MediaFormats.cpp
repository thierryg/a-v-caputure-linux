// SPDX-License-Identifier: MIT
#include "domain/MediaFormats.h"

#include <algorithm>
#include <array>
#include <cctype>

namespace lcs {
namespace {

std::string lowerExtension(std::string_view path) {
    const auto slash = path.find_last_of('/');
    const auto name = slash == std::string_view::npos ? path : path.substr(slash + 1);
    const auto dot = name.find_last_of('.');
    if (dot == std::string_view::npos || dot == 0) {
        return {};
    }
    std::string ext(name.substr(dot + 1));
    std::transform(ext.begin(), ext.end(), ext.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return ext;
}

Status requireRange(std::string_view name, int value, int low, int high) {
    if (value >= low && value <= high) {
        return {};
    }
    return Error(ErrorCode::InvalidArgument,
                 std::string(name) + " must be between " + std::to_string(low) + " and " +
                     std::to_string(high) + ", got " + std::to_string(value));
}

/// Returns the first failure of a list of checks.
Status firstFailure(std::initializer_list<Status> checks) {
    for (const auto& check : checks) {
        if (!check) {
            return check;
        }
    }
    return {};
}

} // namespace

#define LCS_ENUM_VALUES(Type, ...)                                                                 \
    template <>                                                                                    \
    std::span<const Type> allValues<Type>() noexcept {                                             \
        using enum Type;                                                                           \
        static constexpr std::array values{__VA_ARGS__};                                           \
        return values;                                                                             \
    }

LCS_ENUM_VALUES(ImageFormat, Png, Jpeg, WebP, Bmp, Tiff, Avif)
LCS_ENUM_VALUES(Container, Mp4, Mkv, WebM, Mov)
LCS_ENUM_VALUES(VideoCodec, H264, Hevc, Av1, Vp9, Vp8)
LCS_ENUM_VALUES(AudioCodec, Aac, Opus, Flac, Pcm)
LCS_ENUM_VALUES(RateControl, ConstantQuality, VariableBitrate, ConstantBitrate)
LCS_ENUM_VALUES(HardwareMode, Automatic, SoftwareOnly, VaApi, Nvenc, QuickSync, Amf, Vulkan, V4l2,
                RockchipMpp, Jetson, OpenMax)
LCS_ENUM_VALUES(ChromaSubsampling, Yuv420, Yuv422, Yuv444)
LCS_ENUM_VALUES(TiffCompression, None, Lzw, Deflate)
LCS_ENUM_VALUES(PngStrategy, Default, Filtered, HuffmanOnly, Rle)
LCS_ENUM_VALUES(ColorSpace, Bt709, Bt601)
LCS_ENUM_VALUES(ColorRange, Limited, Full)
#undef LCS_ENUM_VALUES

std::string_view toString(ImageFormat v) noexcept {
    switch (v) {
    case ImageFormat::Png:
        return "png";
    case ImageFormat::Jpeg:
        return "jpeg";
    case ImageFormat::WebP:
        return "webp";
    case ImageFormat::Bmp:
        return "bmp";
    case ImageFormat::Tiff:
        return "tiff";
    case ImageFormat::Avif:
        return "avif";
    }
    return "png";
}
std::string_view toString(Container v) noexcept {
    switch (v) {
    case Container::Mp4:
        return "mp4";
    case Container::Mkv:
        return "mkv";
    case Container::WebM:
        return "webm";
    case Container::Mov:
        return "mov";
    }
    return "mp4";
}
std::string_view toString(VideoCodec v) noexcept {
    switch (v) {
    case VideoCodec::H264:
        return "h264";
    case VideoCodec::Hevc:
        return "hevc";
    case VideoCodec::Av1:
        return "av1";
    case VideoCodec::Vp9:
        return "vp9";
    case VideoCodec::Vp8:
        return "vp8";
    }
    return "h264";
}
std::string_view toString(AudioCodec v) noexcept {
    switch (v) {
    case AudioCodec::Aac:
        return "aac";
    case AudioCodec::Opus:
        return "opus";
    case AudioCodec::Flac:
        return "flac";
    case AudioCodec::Pcm:
        return "pcm";
    }
    return "aac";
}
std::string_view toString(RateControl v) noexcept {
    switch (v) {
    case RateControl::ConstantQuality:
        return "quality";
    case RateControl::VariableBitrate:
        return "vbr";
    case RateControl::ConstantBitrate:
        return "cbr";
    }
    return "quality";
}
std::string_view toString(HardwareMode v) noexcept {
    switch (v) {
    case HardwareMode::Automatic:
        return "auto";
    case HardwareMode::SoftwareOnly:
        return "software";
    case HardwareMode::VaApi:
        return "vaapi";
    case HardwareMode::Nvenc:
        return "nvenc";
    case HardwareMode::QuickSync:
        return "qsv";
    case HardwareMode::Amf:
        return "amf";
    case HardwareMode::Vulkan:
        return "vulkan";
    case HardwareMode::V4l2:
        return "v4l2";
    case HardwareMode::RockchipMpp:
        return "rkmpp";
    case HardwareMode::Jetson:
        return "nvmpi";
    case HardwareMode::OpenMax:
        return "omx";
    }
    return "auto";
}
std::string_view toString(ChromaSubsampling v) noexcept {
    switch (v) {
    case ChromaSubsampling::Yuv420:
        return "yuv420";
    case ChromaSubsampling::Yuv422:
        return "yuv422";
    case ChromaSubsampling::Yuv444:
        return "yuv444";
    }
    return "yuv420";
}
std::string_view toString(TiffCompression v) noexcept {
    switch (v) {
    case TiffCompression::None:
        return "none";
    case TiffCompression::Lzw:
        return "lzw";
    case TiffCompression::Deflate:
        return "deflate";
    }
    return "none";
}
std::string_view toString(PngStrategy v) noexcept {
    switch (v) {
    case PngStrategy::Default:
        return "default";
    case PngStrategy::Filtered:
        return "filtered";
    case PngStrategy::HuffmanOnly:
        return "huffman";
    case PngStrategy::Rle:
        return "rle";
    }
    return "default";
}
std::string_view toString(ColorSpace v) noexcept {
    return v == ColorSpace::Bt601 ? "bt601" : "bt709";
}
std::string_view toString(ColorRange v) noexcept {
    return v == ColorRange::Full ? "full" : "limited";
}

std::string_view extensionOf(ImageFormat format) noexcept {
    return format == ImageFormat::Jpeg ? "jpg" : toString(format);
}
std::string_view extensionOf(Container container) noexcept {
    return toString(container);
}

std::optional<ImageFormat> imageFormatFromPath(std::string_view path) {
    const std::string ext = lowerExtension(path);
    if (ext == "jpg") {
        return ImageFormat::Jpeg;
    }
    if (ext == "tif") {
        return ImageFormat::Tiff;
    }
    return fromString<ImageFormat>(ext);
}

std::optional<Container> containerFromPath(std::string_view path) {
    return fromString<Container>(lowerExtension(path));
}

bool isCompatible(Container container, VideoCodec codec) noexcept {
    switch (container) {
    case Container::Mkv:
        return true;
    case Container::Mp4:
        return codec != VideoCodec::Vp8;
    case Container::Mov:
        return codec == VideoCodec::H264 || codec == VideoCodec::Hevc;
    case Container::WebM:
        return codec == VideoCodec::Vp8 || codec == VideoCodec::Vp9 || codec == VideoCodec::Av1;
    }
    return false;
}

bool isCompatible(Container container, AudioCodec codec) noexcept {
    switch (container) {
    case Container::Mkv:
        return true;
    case Container::Mp4:
        return codec == AudioCodec::Aac || codec == AudioCodec::Opus;
    case Container::Mov:
        return codec == AudioCodec::Aac || codec == AudioCodec::Pcm;
    case Container::WebM:
        return codec == AudioCodec::Opus;
    }
    return false;
}

Status ImageEncodingOptions::validate() const {
    return firstFailure({requireRange("PNG compression", pngCompression, 0, 9),
                         requireRange("JPEG quality", jpegQuality, 1, 100),
                         requireRange("WebP quality", webpQuality, 0, 100),
                         requireRange("WebP effort", webpEffort, 0, 6),
                         requireRange("AVIF quality", avifQuality, 0, 100),
                         requireRange("AVIF speed", avifSpeed, 0, 10)});
}

Status VideoEncodingOptions::validate() const {
    if (!isCompatible(container, videoCodec)) {
        return Error(ErrorCode::UnsupportedCodec, std::string(toString(videoCodec)) +
                                                      " video cannot be stored in " +
                                                      std::string(toString(container)));
    }
    if (!isCompatible(container, audioCodec)) {
        return Error(ErrorCode::UnsupportedCodec, std::string(toString(audioCodec)) +
                                                      " audio cannot be stored in " +
                                                      std::string(toString(container)));
    }
    if (audioCodec == AudioCodec::Opus && audioSampleRate == 44100) {
        return Error(ErrorCode::InvalidArgument, "Opus does not support 44100 Hz; use 48000 Hz");
    }
    return firstFailure({requireRange("frame rate", framesPerSecond, 1, 240),
                         requireRange("quality", quality, 0, 63),
                         requireRange("video bitrate", videoBitrateKbps, 100, 500000),
                         requireRange("audio bitrate", audioBitrateKbps, 16, 1024),
                         requireRange("audio sample rate", audioSampleRate, 8000, 192000),
                         requireRange("audio channels", audioChannels, 1, 2),
                         requireRange("GOP size", gopSize, 0, 6000),
                         requireRange("encoder threads", threads, 0, 256),
                         requireRange("output width", width, 0, 16384),
                         requireRange("output height", height, 0, 16384)});
}

} // namespace lcs
