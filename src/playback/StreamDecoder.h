// SPDX-License-Identifier: MIT
/// \file StreamDecoder.h
/// \brief Reads and decodes one stream of a media file. Private to playback.
#pragma once

#include "encoding/video/Ffmpeg.h"

#include <chrono>
#include <filesystem>

namespace lcs::ffmpeg {

using FormatContextPtr = CPtrPtrHandle<AVFormatContext, avformat_close_input>;
using Microseconds = std::chrono::microseconds;

/// Each decoder opens the file for itself, so sound and picture need no shared queue.
class StreamDecoder {
public:
    [[nodiscard]] static Result<StreamDecoder> open(const std::filesystem::path& file,
                                                    AVMediaType type);

    /// Decodes the next frame. \return false at the end of the file.
    [[nodiscard]] Result<bool> next(AVFrame& frame);
    /// Continues at or before \p position; the caller skips the frames that are too early.
    [[nodiscard]] Status seek(Microseconds position);

    [[nodiscard]] Microseconds timeOf(const AVFrame& frame) const;
    /// Zero when the file does not tell.
    [[nodiscard]] Microseconds duration() const;
    [[nodiscard]] const AVCodecContext& codec() const { return *codec_; }

private:
    StreamDecoder() = default;

    FormatContextPtr format_;
    CodecContextPtr codec_;
    PacketPtr packet_;
    int stream_ = 0;
    int seekStream_ = 0; ///< The picture, whose key frames are the possible targets.
    bool draining_ = false;
};

/// Converts decoded pictures to packed 32-bit images.
class PictureConverter {
public:
    /// The result fits in \p bounds and is never enlarged; empty bounds keep the size.
    [[nodiscard]] Result<Image> convert(const AVFrame& frame, Size bounds);

private:
    ScalerPtr scaler_;
    FramePtr output_;
    int width_ = 0;
    int height_ = 0;
    int format_ = -1;
    int colorSpace_ = -1;
    int colorRange_ = -1;
};

} // namespace lcs::ffmpeg
