// SPDX-License-Identifier: MIT
#include "audio/AudioServer.h"
#include "core/Handle.h"
#include "core/Logger.h"
#include "core/ProjectInfo.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <jack/jack.h>
#include <jack/ringbuffer.h>
#include <set>
#include <thread>
extern "C" {
#include <libavutil/channel_layout.h>
#include <libavutil/opt.h>
#include <libswresample/swresample.h>
}

namespace lcs {
namespace {

using namespace std::chrono_literals;
constexpr std::size_t kInputs = 2;
constexpr std::size_t kRingSeconds = 1;

struct ClientDeleter {
    void operator()(jack_client_t* client) const noexcept { jack_client_close(client); }
};
using Client = std::unique_ptr<jack_client_t, ClientDeleter>;
struct PortsDeleter {
    void operator()(const char** ports) const noexcept { jack_free(ports); }
};
struct RingDeleter {
    void operator()(jack_ringbuffer_t* ring) const noexcept { jack_ringbuffer_free(ring); }
};
struct ResamplerDeleter {
    void operator()(SwrContext* context) const noexcept { swr_free(&context); }
};

Result<Client> connectClient() {
    jack_status_t status{};
    // NoStartServer: never start a daemon as a side effect.
    Client client(jack_client_open(project::kExecutable, JackNoStartServer, &status));
    if (!client) {
        return Error(ErrorCode::AudioUnavailable, "cannot connect to a JACK server");
    }
    return client;
}

std::vector<std::string> ports(jack_client_t* client, const char* pattern, unsigned long flags) {
    const std::unique_ptr<const char*, PortsDeleter> list(
        jack_get_ports(client, pattern, JACK_DEFAULT_AUDIO_TYPE, flags));
    std::vector<std::string> names;
    for (const char** name = list.get(); name && *name; ++name) {
        names.emplace_back(*name);
    }
    return names;
}
std::string clientOf(const std::string& port) {
    return port.substr(0, port.find(':'));
}

/// Output ports to record, one list per input channel.
Result<std::array<std::vector<std::string>, kInputs>> route(jack_client_t* client,
                                                            const AudioSource& source) {
    std::array<std::vector<std::string>, kInputs> routes;
    if (source.kind == AudioSourceKind::SystemOutput) {
        // JACK has no monitor of its outputs. The same signal is what feeds the playback ports.
        const auto playback = ports(client, nullptr, JackPortIsInput | JackPortIsPhysical);
        for (std::size_t i = 0; i < playback.size(); ++i) {
            const jack_port_t* port = jack_port_by_name(client, playback[i].c_str());
            const std::unique_ptr<const char*, PortsDeleter> feeding(
                jack_port_get_all_connections(client, port));
            for (const char** name = feeding.get(); name && *name; ++name) {
                routes[i % kInputs].emplace_back(*name);
            }
        }
        return routes; // Empty = nothing plays yet; reroute() follows later connections.
    }
    std::vector<std::string> outputs;
    if (source.kind == AudioSourceKind::Microphone && source.id == "default") {
        outputs = ports(client, nullptr, JackPortIsOutput | JackPortIsPhysical);
    } else {
        for (const auto& port : ports(client, nullptr, JackPortIsOutput)) {
            if (clientOf(port) == source.id) {
                outputs.push_back(port);
            }
        }
    }
    if (outputs.empty()) {
        return Error(ErrorCode::AudioDeviceLost,
                     "the JACK client '" + source.id + "' has no output port");
    }
    for (std::size_t i = 0; i < kInputs; ++i) {
        routes[i].push_back(outputs[std::min(i, outputs.size() - 1)]); // Mono feeds both channels.
    }
    return routes;
}

class JackAudioCapture final : public IAudioCapture {
public:
    ~JackAudioCapture() override { JackAudioCapture::stop(); }

    Status start(const AudioSource& source, const AudioFormat& format, IAudioSink& sink) override {
        stop();
        auto client = connectClient();
        if (!client) {
            return client.error();
        }
        client_ = std::move(*client);
        source_ = source;
        sink_ = &sink;
        lost_ = false;
        const int rate = static_cast<int>(jack_get_sample_rate(client_.get()));
        if (const Status status = openResampler(rate, format); !status) {
            return status;
        }
        ring_.reset(jack_ringbuffer_create(static_cast<std::size_t>(rate) * kRingSeconds * kInputs *
                                           sizeof(float)));
        if (!ring_) {
            return Error(ErrorCode::AudioUnavailable, "cannot allocate the JACK ring buffer");
        }
        for (std::size_t i = 0; i < kInputs; ++i) {
            ports_[i] = jack_port_register(client_.get(), ("in_" + std::to_string(i + 1)).c_str(),
                                           JACK_DEFAULT_AUDIO_TYPE, JackPortIsInput, 0);
            if (!ports_[i]) {
                return Error(ErrorCode::AudioUnavailable, "cannot register a JACK port");
            }
        }
        jack_set_process_callback(
            client_.get(),
            [](jack_nframes_t frames, void* self) {
                return static_cast<JackAudioCapture*>(self)->process(frames);
            },
            this);
        jack_on_shutdown(
            client_.get(), [](void* self) { static_cast<JackAudioCapture*>(self)->lost_ = true; },
            this);
        if (jack_activate(client_.get()) != 0) {
            return Error(ErrorCode::AudioUnavailable, "cannot activate the JACK client");
        }
        if (const Status status = reroute(); !status) {
            return status;
        }
        channels_ = static_cast<std::size_t>(format.channels);
        thread_ = std::jthread([this](const std::stop_token& stop) { deliver(stop); });
        logInfo("audio.jack", "audio capture started",
                {{"source", source.id}, {"serverRate", std::to_string(rate)}});
        return {};
    }

    void stop() override {
        thread_ = {}; // Requests a stop and joins.
        client_.reset();
        ring_.reset();
        resampler_.reset();
    }

private:
    Status openResampler(int serverRate, const AudioFormat& format) {
        SwrContext* context = nullptr;
#if LIBAVUTIL_VERSION_INT >= AV_VERSION_INT(57, 28, 100)
        AVChannelLayout input{};
        AVChannelLayout output{};
        av_channel_layout_default(&input, static_cast<int>(kInputs));
        av_channel_layout_default(&output, format.channels);
        swr_alloc_set_opts2(&context, &output, AV_SAMPLE_FMT_FLT, format.sampleRate, &input,
                            AV_SAMPLE_FMT_FLT, serverRate, 0, nullptr);
#else
        context = swr_alloc_set_opts(nullptr, av_get_default_channel_layout(format.channels),
                                     AV_SAMPLE_FMT_FLT, format.sampleRate,
                                     av_get_default_channel_layout(static_cast<int>(kInputs)),
                                     AV_SAMPLE_FMT_FLT, serverRate, 0, nullptr);
#endif
        resampler_.reset(context);
        if (!context || swr_init(context) < 0) {
            return Error(ErrorCode::AudioUnavailable,
                         "cannot convert the sample rate of the JACK server");
        }
        return {};
    }

    /// Real-time thread: no locks, no allocation, no system calls.
    int process(jack_nframes_t frames) noexcept {
        std::array<const float*, kInputs> in{};
        for (std::size_t i = 0; i < kInputs; ++i) {
            in[i] = static_cast<const float*>(jack_port_get_buffer(ports_[i], frames));
        }
        for (jack_nframes_t f = 0; f < frames; ++f) {
            const std::array<float, kInputs> sample{in[0][f], in[1][f]};
            if (jack_ringbuffer_write_space(ring_.get()) < sizeof sample) {
                break; // The delivery thread is stuck; the mixer replaces the gap with silence.
            }
            jack_ringbuffer_write(ring_.get(), reinterpret_cast<const char*>(sample.data()),
                                  sizeof sample);
        }
        return 0;
    }

    /// Connects the inputs to the current source; connecting twice is harmless.
    Status reroute() {
        const auto routes = route(client_.get(), source_);
        if (!routes) {
            return routes.error();
        }
        for (std::size_t i = 0; i < kInputs; ++i) {
            for (const auto& output : (*routes)[i]) {
                if (clientOf(output) != jack_get_client_name(client_.get()) &&
                    jack_port_connected_to(ports_[i], output.c_str()) == 0) {
                    jack_connect(client_.get(), output.c_str(), jack_port_name(ports_[i]));
                }
            }
        }
        return {};
    }

    void deliver(const std::stop_token& stop) {
        std::vector<float> input;
        std::vector<float> output;
        int idle = 0;
        while (!stop.stop_requested()) {
            constexpr int kPollsBetweenRouting = 50;
            if (lost_) {
                sink_->onSourceLost(Error(ErrorCode::AudioDeviceLost, "the JACK server stopped"));
                return;
            }
            if (++idle % kPollsBetweenRouting == 0) {
                if (const Status status = reroute(); !status) {
                    sink_->onSourceLost(status.error());
                    return;
                }
            }
            const std::size_t frames =
                jack_ringbuffer_read_space(ring_.get()) / (kInputs * sizeof(float));
            if (frames > 0) {
                input.resize(frames * kInputs);
                jack_ringbuffer_read(ring_.get(), reinterpret_cast<char*>(input.data()),
                                     input.size() * sizeof(float));
                const int capacity =
                    swr_get_out_samples(resampler_.get(), static_cast<int>(frames));
                output.resize(static_cast<std::size_t>(std::max(capacity, 0)) * channels_);
                auto* out = reinterpret_cast<std::uint8_t*>(output.data());
                const auto* in = reinterpret_cast<const std::uint8_t*>(input.data());
                const int converted =
                    swr_convert(resampler_.get(), &out, capacity, &in, static_cast<int>(frames));
                if (converted > 0) {
                    sink_->onSamples(
                        {output.data(), static_cast<std::size_t>(converted) * channels_});
                }
            }
            std::this_thread::sleep_for(10ms);
        }
    }

    Client client_;
    AudioSource source_;
    IAudioSink* sink_ = nullptr;
    std::array<jack_port_t*, kInputs> ports_{};
    std::unique_ptr<jack_ringbuffer_t, RingDeleter> ring_;
    std::unique_ptr<SwrContext, ResamplerDeleter> resampler_;
    std::size_t channels_ = 2;
    std::atomic<bool> lost_{false};
    std::jthread thread_;
};

class JackAudioBackend final : public IAudioBackend {
public:
    JackAudioBackend() {
        // The library prints to stderr when no server runs, which is a normal case here.
        jack_set_error_function([](const char* text) { logDebug("audio.jack", text); });
        jack_set_info_function([](const char* text) { logDebug("audio.jack", text); });
    }
    Result<std::string> serverDescription() override {
        const auto client = connectClient();
        if (!client) {
            return client.error();
        }
        return "JACK, " + std::to_string(jack_get_sample_rate(client->get())) + " Hz";
    }
    Result<std::vector<AudioSource>> sources() override {
        const auto client = connectClient();
        if (!client) {
            return client.error();
        }
        std::vector<AudioSource> sources;
        std::set<std::string> physical;
        for (const auto& port :
             ports(client->get(), nullptr, JackPortIsOutput | JackPortIsPhysical)) {
            if (physical.insert(clientOf(port)).second) {
                sources.push_back({AudioSourceKind::Microphone, clientOf(port),
                                   "JACK inputs of " + clientOf(port), 0});
            }
        }
        if (!ports(client->get(), nullptr, JackPortIsInput | JackPortIsPhysical).empty()) {
            sources.push_back({AudioSourceKind::SystemOutput, "playback", "JACK playback", 0});
        }
        std::set<std::string> seen;
        for (const auto& port : ports(client->get(), nullptr, JackPortIsOutput)) {
            const std::string name = clientOf(port);
            if (!physical.contains(name) && seen.insert(name).second) {
                sources.push_back({AudioSourceKind::Application, name, name, 0});
            }
        }
        return sources;
    }
    std::unique_ptr<IAudioCapture> createCapture() override {
        return std::make_unique<JackAudioCapture>();
    }
};

} // namespace

std::unique_ptr<IAudioBackend> createJackAudioBackend() {
    return std::make_unique<JackAudioBackend>();
}

} // namespace lcs
