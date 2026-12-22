// SPDX-License-Identifier: MIT
#include "audio/AudioMixer.h"

#include "core/Logger.h"

#include <algorithm>
#include <cmath>

namespace lcs {

class AudioMixer::Input final : public IAudioSink {
public:
    Input(AudioMixer& mixer, std::string name, float gain)
        : mixer_(mixer), name_(std::move(name)), gain_(gain), capacity_(mixer.maxBacklogSamples_),
          channels_(static_cast<std::size_t>(mixer.format_.channels)) {}

    void onSamples(std::span<const float> samples) override {
        if (!mixer_.active_.load(std::memory_order_acquire)) {
            return;
        }
        const std::lock_guard lock(mutex_);
        if (queue_.empty()) {
            align(samples);
        }
        queue_.insert(queue_.end(), samples.begin(), samples.end());
        if (queue_.size() > capacity_) {
            // Trim to half the limit so that a steady drift causes rare, not continuous, cuts.
            std::size_t excess = queue_.size() - capacity_ / 2;
            excess -= excess % channels_;
            queue_.erase(queue_.begin(), queue_.begin() + static_cast<std::ptrdiff_t>(excess));
            dropped_ += excess / channels_;
        }
    }

    void onSourceLost(const Error& error) override {
        logError("audio.mixer", error);
        const std::lock_guard lock(mutex_);
        lost_ = true;
    }

    void addTo(std::vector<float>& out) {
        const std::lock_guard lock(mutex_);
        const std::size_t count = std::min(out.size(), queue_.size());
        for (std::size_t i = 0; i < count; ++i) {
            out[i] += queue_[i] * gain_;
        }
        queue_.erase(queue_.begin(), queue_.begin() + static_cast<std::ptrdiff_t>(count));
    }

    std::uint64_t dropped() const {
        const std::lock_guard lock(mutex_);
        return dropped_;
    }
    bool takeLost() {
        const std::lock_guard lock(mutex_);
        return std::exchange(lost_, false);
    }
    [[nodiscard]] const std::string& name() const { return name_; }

private:
    /// Positions the first samples after a gap: pads with silence, or trims when early.
    void align(std::span<const float>& samples) {
        const auto frames = static_cast<std::int64_t>(samples.size() / channels_);
        const std::int64_t captured = mixer_.timeline_() - frames + mixer_.offsetFrames_.load();
        const std::int64_t lead = captured - mixer_.consumedFrames_.load();
        if (lead > 0) {
            const std::size_t padding = static_cast<std::size_t>(lead) * channels_;
            queue_.resize(std::min(padding, capacity_ / 2 - (capacity_ / 2) % channels_), 0.0F);
        } else {
            samples =
                samples.subspan(static_cast<std::size_t>(std::min(-lead, frames)) * channels_);
        }
    }

    AudioMixer& mixer_;
    std::string name_;
    float gain_;
    std::size_t capacity_;
    std::size_t channels_;
    mutable std::mutex mutex_;
    std::deque<float> queue_;
    std::uint64_t dropped_ = 0;
    bool lost_ = false;
};

AudioMixer::AudioMixer(AudioFormat format, std::chrono::milliseconds maxBacklog, Timeline timeline)
    : format_(format),
      maxBacklogSamples_(static_cast<std::size_t>(format.sampleRate * maxBacklog.count() / 1000) *
                         static_cast<std::size_t>(format.channels)),
      timeline_(std::move(timeline)) {}

AudioMixer::~AudioMixer() = default;

IAudioSink& AudioMixer::addInput(std::string name, float gain) {
    inputs_.push_back(std::make_unique<Input>(*this, std::move(name), gain));
    return *inputs_.back();
}

std::vector<float> AudioMixer::mix(std::size_t frames) {
    std::vector<float> out(frames * static_cast<std::size_t>(format_.channels), 0.0F);
    for (const auto& input : inputs_) {
        input->addTo(out);
    }
    consumedFrames_.fetch_add(static_cast<std::int64_t>(frames));
    float peak = 0.0F;
    for (float& sample : out) {
        sample = std::clamp(sample, -1.0F, 1.0F);
        peak = std::max(peak, std::fabs(sample));
    }
    peak_.store(peak, std::memory_order_relaxed);
    return out;
}

void AudioMixer::setActive(bool active) {
    active_.store(active, std::memory_order_release);
}

void AudioMixer::setOffset(std::chrono::milliseconds offset) {
    offsetFrames_.store(offset.count() * format_.sampleRate / 1000);
}

std::uint64_t AudioMixer::droppedFrames() const {
    std::uint64_t total = 0;
    for (const auto& input : inputs_) {
        total += input->dropped();
    }
    return total;
}

std::vector<std::string> AudioMixer::takeLostSources() {
    std::vector<std::string> names;
    for (const auto& input : inputs_) {
        if (input->takeLost()) {
            names.push_back(input->name());
        }
    }
    return names;
}

} // namespace lcs
