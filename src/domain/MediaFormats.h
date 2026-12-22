// SPDX-License-Identifier: MIT
/// \file MediaFormats.h
/// \brief Formats, codecs, their parameters, and compatibility rules.
#pragma once

#include "core/Result.h"

#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace lcs {

enum class ImageFormat { Png, Jpeg, WebP, Bmp, Tiff, Avif };
enum class Container { Mp4, Mkv, WebM, Mov };
enum class VideoCodec { H264, Hevc, Av1, Vp9, Vp8 };
enum class AudioCodec { Aac, Opus, Flac, Pcm };
enum class RateControl { ConstantQuality, VariableBitrate, ConstantBitrate };
enum class HardwareMode {
    Automatic,
    SoftwareOnly,
    VaApi,       ///< Intel, AMD, and open drivers.
    Nvenc,       ///< NVIDIA.
    QuickSync,   ///< Intel oneVPL.
    Amf,         ///< AMD, FFmpeg 7.1 or later.
    Vulkan,      ///< Vulkan Video on any GPU, FFmpeg 7.1 or later.
    V4l2,        ///< Codec engines of ARM boards such as the Raspberry Pi.
    RockchipMpp, ///< Rockchip; needs an FFmpeg with MPP support.
    Jetson,      ///< NVIDIA Jetson; needs an FFmpeg with nvmpi support.
    OpenMax,     ///< Old Raspberry Pi systems.
};
enum class ChromaSubsampling { Yuv420, Yuv422, Yuv444 };
enum class TiffCompression { None, Lzw, Deflate };
enum class PngStrategy { Default, Filtered, HuffmanOnly, Rle };
enum class ColorSpace { Bt709, Bt601 };
enum class ColorRange { Limited, Full };

/// Canonical identifiers used in the configuration file, CLI, and logs.
[[nodiscard]] std::string_view toString(ImageFormat v) noexcept;
[[nodiscard]] std::string_view toString(Container v) noexcept;
[[nodiscard]] std::string_view toString(VideoCodec v) noexcept;
[[nodiscard]] std::string_view toString(AudioCodec v) noexcept;
[[nodiscard]] std::string_view toString(RateControl v) noexcept;
[[nodiscard]] std::string_view toString(HardwareMode v) noexcept;
[[nodiscard]] std::string_view toString(ChromaSubsampling v) noexcept;
[[nodiscard]] std::string_view toString(TiffCompression v) noexcept;
[[nodiscard]] std::string_view toString(PngStrategy v) noexcept;
[[nodiscard]] std::string_view toString(ColorSpace v) noexcept;
[[nodiscard]] std::string_view toString(ColorRange v) noexcept;

/// All values of an enumeration, in display order.
template <typename E>
[[nodiscard]] std::span<const E> allValues() noexcept;

/// Inverse of toString() for any enumeration that has allValues().
template <typename E>
[[nodiscard]] std::optional<E> fromString(std::string_view text) {
    for (const E value : allValues<E>()) {
        if (toString(value) == text) {
            return value;
        }
    }
    return std::nullopt;
}

/// File extension without the dot.
[[nodiscard]] std::string_view extensionOf(ImageFormat format) noexcept;
[[nodiscard]] std::string_view extensionOf(Container container) noexcept;
/// Detects a format from a file name; comparison is case-insensitive.
[[nodiscard]] std::optional<ImageFormat> imageFormatFromPath(std::string_view path);
[[nodiscard]] std::optional<Container> containerFromPath(std::string_view path);

[[nodiscard]] bool isCompatible(Container container, VideoCodec codec) noexcept;
[[nodiscard]] bool isCompatible(Container container, AudioCodec codec) noexcept;

/// Parameters of every still-image encoder.
struct ImageEncodingOptions {
    ImageFormat format = ImageFormat::Png;
    int pngCompression = 6; ///< 0 (none) – 9 (best).
    PngStrategy pngStrategy = PngStrategy::Default;
    int jpegQuality = 92; ///< 1 – 100.
    ChromaSubsampling jpegSubsampling = ChromaSubsampling::Yuv444;
    bool jpegProgressive = false;
    int webpQuality = 90; ///< 0 – 100.
    bool webpLossless = false;
    int webpEffort = 4; ///< 0 (fast) – 6 (small).
    TiffCompression tiffCompression = TiffCompression::Lzw;
    int avifQuality = 80;      ///< 0 – 100, mapped to the AV1 quantizer.
    int avifSpeed = 8;         ///< 0 (slow) – 10 (fast).
    bool embedMetadata = true; ///< Software name and creation time; never window titles.

    [[nodiscard]] Status validate() const;
};

/// Parameters of a recording, independent from the capture source.
struct VideoEncodingOptions {
    Container container = Container::Mp4;
    VideoCodec videoCodec = VideoCodec::H264;
    AudioCodec audioCodec = AudioCodec::Aac;
    HardwareMode hardware = HardwareMode::Automatic;
    std::string gpu; ///< GpuDevice::id; empty = automatic. A GPU that is absent is ignored.
    int width = 0;   ///< 0 keeps the source width.
    int height = 0;  ///< 0 keeps the source height.
    int framesPerSecond = 30;
    RateControl rateControl = RateControl::ConstantQuality;
    int quality = 23;                ///< CRF/CQ/QP; lower is better.
    int videoBitrateKbps = 8000;     ///< Used by CBR and VBR.
    std::string preset = "veryfast"; ///< x264 naming; mapped per encoder.
    std::string profile;             ///< Empty lets the encoder decide.
    ChromaSubsampling pixelFormat = ChromaSubsampling::Yuv420;
    ColorSpace colorSpace = ColorSpace::Bt709;
    ColorRange colorRange = ColorRange::Limited;
    int gopSize = 0; ///< Keyframe interval in frames; 0 = two seconds.
    int threads = 0; ///< 0 lets the encoder decide.
    int audioBitrateKbps = 160;
    int audioSampleRate = 48000;
    int audioChannels = 2;
    bool fastStart = true; ///< Move the MP4/MOV index to the front when finalizing.

    [[nodiscard]] int effectiveGop() const noexcept {
        return gopSize > 0 ? gopSize : framesPerSecond * 2;
    }
    [[nodiscard]] Status validate() const;
};

} // namespace lcs
