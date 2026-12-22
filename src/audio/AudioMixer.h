// SPDX-License-Identifier: MIT
/// \file AudioMixer.h
/// \brief Merges independently clocked sources into one continuous timeline.
#pragma once

#include "audio/AudioCapture.h"

#include <atomic>
#include <chrono>
#include <cstddef>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <vector>

namespace lcs {

/// Each source delivers samples on its own thread and at its own (slightly
/// different) clock rate. The mixer is *pulled* by the recording clock: a source
/// that is late contributes silence, a source that runs ahead loses its oldest
/// samples. The output length therefore always equals the elapsed recording
/// time, which is what keeps audio and video synchronized.
///
/// When a source (re)starts after silence, its first samples are aligned with the
/// timeline using their arrival time, so gaps never shift the following audio.
class AudioMixer {
public:
    /// \param maxBacklog samples older than this are dropped to bound the latency.
    /// \param timeline returns the recording position in sample frames; thread-safe.
    using Timeline = std::function<std::int64_t()>;
    AudioMixer(AudioFormat format, std::chrono::milliseconds maxBacklog, Timeline timeline);
    ~AudioMixer();
    AudioMixer(const AudioMixer&) = delete;
    AudioMixer& operator=(const AudioMixer&) = delete;

    /// Adds an input with a linear \p gain. The returned sink lives as long as the mixer.
    /// Not thread-safe with respect to mix(); add all inputs first.
    IAudioSink& addInput(std::string name, float gain);

    /// Produces exactly \p frames sample frames.
    [[nodiscard]] std::vector<float> mix(std::size_t frames);

    /// While inactive (paused), incoming samples are discarded. Queued samples are kept:
    /// they were captured before the pause and still have to be written.
    void setActive(bool active);

    /// Shifts all sources relative to the video; positive values delay the audio.
    void setOffset(std::chrono::milliseconds offset);

    /// Peak level of the most recent mix, 0.0 – 1.0.
    [[nodiscard]] float peak() const noexcept { return peak_.load(std::memory_order_relaxed); }
    [[nodiscard]] std::uint64_t droppedFrames() const;
    /// Names of the sources lost since the previous call.
    [[nodiscard]] std::vector<std::string> takeLostSources();

private:
    class Input;
    AudioFormat format_;
    std::size_t maxBacklogSamples_;
    Timeline timeline_;
    std::atomic<std::int64_t> consumedFrames_{0};
    std::atomic<std::int64_t> offsetFrames_{0};
    std::atomic<bool> active_{false};
    std::vector<std::unique_ptr<Input>> inputs_;
    std::atomic<float> peak_{0.0F};
};

} // namespace lcs
