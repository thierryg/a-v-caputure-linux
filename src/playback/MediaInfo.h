// SPDX-License-Identifier: MIT
/// \file MediaInfo.h
/// \brief Technical properties of a recording.
#pragma once

#include "core/Result.h"
#include "domain/Geometry.h"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <stop_token>
#include <string>

namespace lcs {

/// Zero or an empty text means that the file does not tell.
struct VideoInfo {
    std::string container; ///< Description by FFmpeg, such as "Matroska / WebM".
    std::string codec;     ///< Such as "H.264" with its profile.
    Size size;
    std::string pixelFormat; ///< Such as "yuv420p".
    int bitsPerChannel = 0;
    std::string colorSpace; ///< Such as "bt709".
    double framesPerSecond = 0;
    std::int64_t frames = 0;
    std::chrono::milliseconds duration{0};
    std::int64_t bitRate = 0; ///< Of the whole file, in bit/s.

    struct Audio {
        std::string codec;
        int sampleRate = 0;
        int channels = 0;
    };
    std::optional<Audio> audio;
};

/// Reads the headers. Counts the frames by reading the whole file, without decoding, if the
/// container does not store their number; \p stop ends that early.
[[nodiscard]] Result<VideoInfo> readVideoInfo(const std::filesystem::path& file,
                                              const std::stop_token& stop = {});

} // namespace lcs
