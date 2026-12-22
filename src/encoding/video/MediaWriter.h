// SPDX-License-Identifier: MIT
/// \file MediaWriter.h
/// \brief Encoding boundary: raw frames and samples in, container file out.
///
/// Nothing in this interface refers to a capture backend, and no capture
/// backend includes this header. RecordingSession is the only meeting point.
#pragma once

#include "core/Result.h"
#include "domain/Image.h"
#include "domain/MediaFormats.h"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace lcs {

/// One encoder that was considered, and why it was accepted or rejected.
struct EncoderAttempt {
    std::string name;
    HardwareMode technology = HardwareMode::SoftwareOnly;
    bool accepted = false;
    std::string reason;
};

/// Result of encoder selection, shown verbatim in the UI and the diagnostics.
struct EncoderSelection {
    std::string name;
    HardwareMode technology = HardwareMode::SoftwareOnly;
    std::vector<EncoderAttempt> attempts;
};

struct MediaWriterConfig {
    std::filesystem::path path;
    VideoEncodingOptions options;
    Size sourceSize;
    bool withAudio = false;
};

/// Writes one media file.
///
/// Threading: writeVideo() and writeAudio() may be called concurrently from one
/// thread each. open() must happen before, and finish() after, all writes.
class IMediaWriter {
public:
    virtual ~IMediaWriter() = default;

    [[nodiscard]] virtual Result<EncoderSelection> open(const MediaWriterConfig& config) = 0;
    /// Encodes one frame at \p frameIndex (units of 1/fps).
    /// \param frame new content, or nullptr to repeat the previous frame.
    [[nodiscard]] virtual Status writeVideo(const FrameView* frame, std::int64_t frameIndex) = 0;
    /// Appends interleaved float samples; the audio timeline is contiguous.
    [[nodiscard]] virtual Status writeAudio(std::span<const float> interleaved) = 0;
    /// Flushes the encoders and writes the index. The file is valid only afterwards.
    [[nodiscard]] virtual Status finish() = 0;
    [[nodiscard]] virtual std::uint64_t bytesWritten() const = 0;
};

[[nodiscard]] std::unique_ptr<IMediaWriter> createFfmpegMediaWriter();

} // namespace lcs
