// SPDX-License-Identifier: MIT
/// \file AudioSink.h
/// \brief Sound output for the playback of recordings.
#pragma once

#include "core/Result.h"

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>

namespace lcs {

inline constexpr int kPlaybackRate = 48000;
inline constexpr int kPlaybackChannels = 2;

/// Accepts interleaved 16-bit stereo samples at kPlaybackRate. Used by one thread.
class IPlaybackSink {
public:
    virtual ~IPlaybackSink() = default;
    /// Blocks while the buffer of the device, about 100 ms, is full.
    [[nodiscard]] virtual Status write(std::span<const std::int16_t> samples) = 0;
    /// Time until a sample written now becomes audible.
    [[nodiscard]] virtual std::chrono::microseconds latency() = 0;
    /// Drops what is not audible yet.
    virtual void flush() = 0;
};

using AudioSinkFactory = std::function<Result<std::unique_ptr<IPlaybackSink>>()>;

/// Opens the default output of PulseAudio (or PipeWire's replacement), else that of ALSA.
[[nodiscard]] Result<std::unique_ptr<IPlaybackSink>> openAudioSink();

} // namespace lcs
