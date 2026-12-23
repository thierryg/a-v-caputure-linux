// SPDX-License-Identifier: MIT
#include "playback/AudioSink.h"

#include "core/Handle.h"
#include "core/ProjectInfo.h"

#include <pulse/error.h>
#include <pulse/simple.h>
#include <string>
#ifdef LCS_HAVE_ALSA
#include <alsa/asoundlib.h>
#endif

namespace lcs {
namespace {

constexpr std::chrono::milliseconds kBuffer{100};
constexpr std::size_t kFrameBytes = kPlaybackChannels * sizeof(std::int16_t);

class PulseSink final : public IPlaybackSink {
public:
    static Result<std::unique_ptr<IPlaybackSink>> open() {
        constexpr auto kUnset = static_cast<std::uint32_t>(-1);
        constexpr auto kBytesPerMs = static_cast<std::uint32_t>(kFrameBytes * kPlaybackRate / 1000);
        const pa_sample_spec format{PA_SAMPLE_S16NE, kPlaybackRate, kPlaybackChannels};
        const pa_buffer_attr buffer{kUnset,
                                    kBytesPerMs * static_cast<std::uint32_t>(kBuffer.count()),
                                    kBytesPerMs * 20, kUnset, kUnset};
        int error = 0;
        Stream stream(pa_simple_new(nullptr, project::kName, PA_STREAM_PLAYBACK, nullptr,
                                    "Playback", &format, nullptr, &buffer, &error));
        if (!stream) {
            return Error(ErrorCode::AudioUnavailable,
                         std::string("PulseAudio playback: ") + pa_strerror(error));
        }
        return std::unique_ptr<IPlaybackSink>(new PulseSink(std::move(stream)));
    }

    Status write(std::span<const std::int16_t> samples) override {
        int error = 0;
        if (pa_simple_write(stream_.get(), samples.data(), samples.size_bytes(), &error) < 0) {
            return Error(ErrorCode::AudioDeviceLost,
                         std::string("PulseAudio playback: ") + pa_strerror(error));
        }
        return {};
    }
    std::chrono::microseconds latency() override {
        int error = 0;
        const pa_usec_t value = pa_simple_get_latency(stream_.get(), &error);
        return std::chrono::microseconds(
            value == static_cast<pa_usec_t>(-1) ? 0 : static_cast<std::int64_t>(value));
    }
    void flush() override { pa_simple_flush(stream_.get(), nullptr); }

private:
    using Stream = CHandle<pa_simple, pa_simple_free>;
    explicit PulseSink(Stream stream) : stream_(std::move(stream)) {}
    Stream stream_;
};

#ifdef LCS_HAVE_ALSA
class AlsaSink final : public IPlaybackSink {
public:
    static Result<std::unique_ptr<IPlaybackSink>> open() {
        snd_pcm_t* raw = nullptr;
        int result = snd_pcm_open(&raw, "default", SND_PCM_STREAM_PLAYBACK, 0);
        Device device(raw);
        if (result >= 0) {
            result = snd_pcm_set_params(
                raw, SND_PCM_FORMAT_S16, SND_PCM_ACCESS_RW_INTERLEAVED, kPlaybackChannels,
                kPlaybackRate, 1,
                static_cast<unsigned>(std::chrono::microseconds(kBuffer).count()));
        }
        if (result < 0) {
            return Error(ErrorCode::AudioUnavailable,
                         std::string("ALSA playback: ") + snd_strerror(result));
        }
        return std::unique_ptr<IPlaybackSink>(new AlsaSink(std::move(device)));
    }

    Status write(std::span<const std::int16_t> samples) override {
        while (samples.size() >= kPlaybackChannels) {
            snd_pcm_sframes_t written =
                snd_pcm_writei(device_.get(), samples.data(), samples.size() / kPlaybackChannels);
            if (written < 0) {
                written = snd_pcm_recover(device_.get(), static_cast<int>(written), 1);
            }
            if (written < 0) {
                return Error(ErrorCode::AudioDeviceLost,
                             std::string("ALSA playback: ") +
                                 snd_strerror(static_cast<int>(written)));
            }
            samples = samples.subspan(static_cast<std::size_t>(written) * kPlaybackChannels);
        }
        return {};
    }
    std::chrono::microseconds latency() override {
        snd_pcm_sframes_t frames = 0;
        if (snd_pcm_delay(device_.get(), &frames) < 0 || frames < 0) {
            frames = 0;
        }
        return std::chrono::microseconds(static_cast<std::int64_t>(frames) * 1'000'000 /
                                         kPlaybackRate);
    }
    void flush() override {
        snd_pcm_drop(device_.get());
        snd_pcm_prepare(device_.get());
    }

private:
    using Device = CHandle<snd_pcm_t, snd_pcm_close>;
    explicit AlsaSink(Device device) : device_(std::move(device)) {}
    Device device_;
};
#endif

} // namespace

Result<std::unique_ptr<IPlaybackSink>> openAudioSink() {
    auto sink = PulseSink::open();
#ifdef LCS_HAVE_ALSA
    if (!sink) {
        if (auto alsa = AlsaSink::open()) {
            return alsa;
        }
    }
#endif
    return sink;
}

} // namespace lcs
