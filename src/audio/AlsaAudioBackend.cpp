// SPDX-License-Identifier: MIT
#include "audio/AudioServer.h"
#include "core/Logger.h"

#include <alsa/asoundlib.h>
#include <optional>
#include <thread>

namespace lcs {
namespace {

constexpr unsigned kLatencyMicroseconds = 100'000;
constexpr int kPollMilliseconds = 100;
constexpr std::string_view kLoopbackDriver = "Loopback";

struct PcmDeleter {
    void operator()(snd_pcm_t* pcm) const noexcept { snd_pcm_close(pcm); }
};
struct ControlDeleter {
    void operator()(snd_ctl_t* control) const noexcept { snd_ctl_close(control); }
};

void ignoreMessage(const char*, int, const char*, int, const char*, ...) {}

struct Card {
    std::string id;
    std::string name;
    std::string driver;
    std::vector<int> captureDevices;
};

std::vector<Card> cards() {
    std::vector<Card> found;
    for (int index = -1; snd_card_next(&index) == 0 && index >= 0;) {
        snd_ctl_t* raw = nullptr;
        if (snd_ctl_open(&raw, ("hw:" + std::to_string(index)).c_str(), SND_CTL_READONLY) < 0) {
            continue;
        }
        const std::unique_ptr<snd_ctl_t, ControlDeleter> control(raw);
        snd_ctl_card_info_t* info = nullptr;
        snd_ctl_card_info_alloca(&info);
        if (snd_ctl_card_info(raw, info) < 0) {
            continue;
        }
        Card card{snd_ctl_card_info_get_id(info),
                  snd_ctl_card_info_get_name(info),
                  snd_ctl_card_info_get_driver(info),
                  {}};
        for (int device = -1; snd_ctl_pcm_next_device(raw, &device) == 0 && device >= 0;) {
            snd_pcm_info_t* pcm = nullptr;
            snd_pcm_info_alloca(&pcm);
            snd_pcm_info_set_device(pcm, static_cast<unsigned>(device));
            snd_pcm_info_set_stream(pcm, SND_PCM_STREAM_CAPTURE);
            if (snd_ctl_pcm_info(raw, pcm) == 0) {
                card.captureDevices.push_back(device);
            }
        }
        found.push_back(std::move(card));
    }
    return found;
}

std::string deviceName(const Card& card, int device) {
    // plughw converts sample formats and rates in the library.
    return "plughw:CARD=" + card.id + ",DEV=" + std::to_string(device);
}

class AlsaAudioCapture final : public IAudioCapture {
public:
    ~AlsaAudioCapture() override { AlsaAudioCapture::stop(); }

    Status start(const AudioSource& source, const AudioFormat& format, IAudioSink& sink) override {
        stop();
        const auto name = resolve(source);
        if (!name) {
            return name.error();
        }
        snd_pcm_t* raw = nullptr;
        int result = snd_pcm_open(&raw, name->c_str(), SND_PCM_STREAM_CAPTURE, SND_PCM_NONBLOCK);
        if (result < 0) {
            return Error(ErrorCode::AudioUnavailable,
                         "cannot open the ALSA device " + *name + ": " + snd_strerror(result));
        }
        pcm_.reset(raw);
        result =
            snd_pcm_set_params(raw, SND_PCM_FORMAT_FLOAT, SND_PCM_ACCESS_RW_INTERLEAVED,
                               static_cast<unsigned>(format.channels),
                               static_cast<unsigned>(format.sampleRate), 1, kLatencyMicroseconds);
        if (result >= 0) {
            result = snd_pcm_start(raw);
        }
        if (result < 0) {
            pcm_.reset();
            return Error(ErrorCode::AudioUnavailable,
                         "the ALSA device " + *name +
                             " refused the format: " + snd_strerror(result));
        }
        thread_ = std::jthread([this, &sink, channels = static_cast<std::size_t>(format.channels),
                                period = format.sampleRate / 50](const std::stop_token& stop) {
            read(stop, sink, channels, static_cast<snd_pcm_uframes_t>(period));
        });
        logInfo("audio.alsa", "audio capture started", {{"device", *name}});
        return {};
    }

    void stop() override {
        thread_ = {}; // Requests a stop and joins; the poll timeout bounds the wait.
        pcm_.reset();
    }

private:
    static Result<std::string> resolve(const AudioSource& source) {
        if (source.kind == AudioSourceKind::Application) {
            return Error(
                ErrorCode::UnsupportedFeature,
                "ALSA cannot record a single application; use PulseAudio, PipeWire, or JACK");
        }
        if (source.id != "default") {
            return source.id;
        }
        if (source.kind == AudioSourceKind::Microphone) {
            return std::string("default");
        }
        for (const auto& card : cards()) {
            if (card.driver == kLoopbackDriver && !card.captureDevices.empty()) {
                return deviceName(card, card.captureDevices.back());
            }
        }
        return Error(ErrorCode::UnsupportedFeature,
                     "ALSA alone cannot record the system audio; load the snd-aloop kernel module "
                     "or run a sound server");
    }

    void read(const std::stop_token& stop, IAudioSink& sink, std::size_t channels,
              snd_pcm_uframes_t period) {
        std::vector<float> samples(period * channels);
        while (!stop.stop_requested()) {
            snd_pcm_sframes_t frames = snd_pcm_wait(pcm_.get(), kPollMilliseconds);
            if (frames == 0) {
                continue; // Timeout.
            }
            if (frames > 0) {
                frames = snd_pcm_readi(pcm_.get(), samples.data(), period);
            }
            if (frames > 0) {
                sink.onSamples({samples.data(), static_cast<std::size_t>(frames) * channels});
                continue;
            }
            if (frames == 0 || frames == -EAGAIN) {
                continue;
            }
            // Overruns and suspends are recoverable; an unplugged device is not.
            if (snd_pcm_recover(pcm_.get(), static_cast<int>(frames), 1) < 0 ||
                snd_pcm_start(pcm_.get()) < 0) {
                sink.onSourceLost(
                    Error(ErrorCode::AudioDeviceLost,
                          std::string("ALSA: ") + snd_strerror(static_cast<int>(frames))));
                return;
            }
        }
    }

    std::unique_ptr<snd_pcm_t, PcmDeleter> pcm_;
    std::jthread thread_;
};

class AlsaAudioBackend final : public IAudioBackend {
public:
    AlsaAudioBackend() {
        // The library prints every failed probe to stderr by default.
        snd_lib_error_set_handler(ignoreMessage);
    }
    Result<std::string> serverDescription() override {
        if (cards().empty() && !defaultExists()) {
            return Error(ErrorCode::AudioUnavailable, "ALSA found no sound card");
        }
        return std::string("ALSA ") + snd_asoundlib_version();
    }
    Result<std::vector<AudioSource>> sources() override {
        std::vector<AudioSource> sources;
        for (const auto& card : cards()) {
            const auto kind = card.driver == kLoopbackDriver ? AudioSourceKind::SystemOutput
                                                             : AudioSourceKind::Microphone;
            for (const int device : card.captureDevices) {
                sources.push_back({kind, deviceName(card, device),
                                   card.name + " (" + std::to_string(device) + ")", 0});
            }
        }
        return sources;
    }
    std::unique_ptr<IAudioCapture> createCapture() override {
        return std::make_unique<AlsaAudioCapture>();
    }

private:
    /// A configuration file may define "default" without any hardware, e.g. over a network.
    static bool defaultExists() {
        snd_pcm_t* pcm = nullptr;
        if (snd_pcm_open(&pcm, "default", SND_PCM_STREAM_CAPTURE, SND_PCM_NONBLOCK) < 0) {
            return false;
        }
        snd_pcm_close(pcm);
        return true;
    }
};

} // namespace

std::unique_ptr<IAudioBackend> createAlsaAudioBackend() {
    return std::make_unique<AlsaAudioBackend>();
}

} // namespace lcs
