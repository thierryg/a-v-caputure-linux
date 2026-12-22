// SPDX-License-Identifier: MIT
#include "audio/AudioCapture.h"
#include "core/Handle.h"
#include "core/Logger.h"
#include "core/ProjectInfo.h"

#include <cstring>
#include <pulse/pulseaudio.h>

namespace lcs {
namespace {

constexpr pa_usec_t kFragmentUsec = 20 * PA_USEC_PER_MSEC;

struct ContextDeleter {
    void operator()(pa_context* context) const noexcept {
        pa_context_disconnect(context);
        pa_context_unref(context);
    }
};
struct MainloopDeleter {
    void operator()(pa_threaded_mainloop* loop) const noexcept {
        pa_threaded_mainloop_stop(loop);
        pa_threaded_mainloop_free(loop);
    }
};

/// Scoped lock on the PulseAudio event thread.
class LoopLock {
public:
    explicit LoopLock(pa_threaded_mainloop* loop) : loop_(loop) {
        pa_threaded_mainloop_lock(loop_);
    }
    ~LoopLock() { pa_threaded_mainloop_unlock(loop_); }
    LoopLock(const LoopLock&) = delete;
    LoopLock& operator=(const LoopLock&) = delete;

private:
    pa_threaded_mainloop* loop_;
};

/// A connection plus the event thread that drives it.
class PulseConnection {
public:
    ~PulseConnection() {
        if (loop_ && context_) {
            const LoopLock lock(loop_.get());
            pa_context_set_state_callback(context_.get(), nullptr, nullptr);
            context_.reset();
        }
    }

    Status open() {
        loop_.reset(pa_threaded_mainloop_new());
        if (!loop_) {
            return Error(ErrorCode::AudioUnavailable, "cannot create the PulseAudio event loop");
        }
        context_.reset(pa_context_new(pa_threaded_mainloop_get_api(loop_.get()), project::kName));
        pa_context_set_state_callback(
            context_.get(),
            [](pa_context*, void* loop) {
                pa_threaded_mainloop_signal(static_cast<pa_threaded_mainloop*>(loop), 0);
            },
            loop_.get());
        // NOAUTOSPAWN: never start a daemon as a side effect.
        if (pa_context_connect(context_.get(), nullptr, PA_CONTEXT_NOAUTOSPAWN, nullptr) < 0 ||
            pa_threaded_mainloop_start(loop_.get()) < 0) {
            return failure("cannot connect to the audio server");
        }
        const LoopLock lock(loop_.get());
        for (;;) {
            const auto state = pa_context_get_state(context_.get());
            if (state == PA_CONTEXT_READY) {
                return {};
            }
            if (!PA_CONTEXT_IS_GOOD(state)) {
                return failure("cannot connect to the audio server");
            }
            pa_threaded_mainloop_wait(loop_.get());
        }
    }

    /// Waits for \p operation. \pre the loop is locked.
    Status wait(pa_operation* operation) {
        if (!operation) {
            return failure("the audio server rejected a request");
        }
        while (pa_operation_get_state(operation) == PA_OPERATION_RUNNING) {
            if (!PA_CONTEXT_IS_GOOD(pa_context_get_state(context_.get()))) {
                pa_operation_unref(operation);
                return failure("the audio server connection was lost");
            }
            pa_threaded_mainloop_wait(loop_.get());
        }
        pa_operation_unref(operation);
        return {};
    }

    [[nodiscard]] Error failure(const std::string& what) const {
        return {ErrorCode::AudioUnavailable,
                what + ": " +
                    pa_strerror(context_ ? pa_context_errno(context_.get()) : PA_ERR_UNKNOWN)};
    }
    [[nodiscard]] pa_threaded_mainloop* loop() const { return loop_.get(); }
    [[nodiscard]] pa_context* context() const { return context_.get(); }

private:
    // Declaration order matters: the context must die before the loop.
    std::unique_ptr<pa_threaded_mainloop, MainloopDeleter> loop_;
    std::unique_ptr<pa_context, ContextDeleter> context_;
};

/// Accumulates the answers of an introspection query.
struct Query {
    pa_threaded_mainloop* loop = nullptr;
    std::vector<AudioSource> sources;
    std::string server;
    std::string defaultSink;
    std::string monitor;
    std::uint32_t sinkOfInput = PA_INVALID_INDEX;
};

std::string property(const pa_proplist* list, const char* key) {
    const char* value = pa_proplist_gets(list, key);
    return value ? value : "";
}

void onServer(pa_context*, const pa_server_info* info, void* data) {
    auto& query = *static_cast<Query*>(data);
    if (info) {
        query.server = std::string(info->server_name ? info->server_name : "?") + " " +
                       (info->server_version ? info->server_version : "?");
        query.defaultSink = info->default_sink_name ? info->default_sink_name : "";
    }
    pa_threaded_mainloop_signal(query.loop, 0);
}

void onSource(pa_context*, const pa_source_info* info, int eol, void* data) {
    auto& query = *static_cast<Query*>(data);
    if (eol || !info) {
        pa_threaded_mainloop_signal(query.loop, 0);
        return;
    }
    const bool monitor = info->monitor_of_sink != PA_INVALID_INDEX;
    query.sources.push_back({monitor ? AudioSourceKind::SystemOutput : AudioSourceKind::Microphone,
                             info->name, info->description ? info->description : info->name, 0});
}

void onSinkInput(pa_context*, const pa_sink_input_info* info, int eol, void* data) {
    auto& query = *static_cast<Query*>(data);
    if (eol || !info) {
        pa_threaded_mainloop_signal(query.loop, 0);
        return;
    }
    query.sinkOfInput = info->sink;
    std::string name = property(info->proplist, PA_PROP_APPLICATION_NAME);
    if (name.empty()) {
        name = info->name ? info->name : "?";
    }
    query.sources.push_back(
        {AudioSourceKind::Application, "stream:" + std::to_string(info->index), name, info->index});
}

void onSink(pa_context*, const pa_sink_info* info, int eol, void* data) {
    auto& query = *static_cast<Query*>(data);
    if (eol || !info) {
        pa_threaded_mainloop_signal(query.loop, 0);
        return;
    }
    query.monitor = info->monitor_source_name;
}

/// Names an output after the device ("Speakers") and not after its monitor source.
void onSinkName(pa_context*, const pa_sink_info* info, int eol, void* data) {
    auto& query = *static_cast<Query*>(data);
    if (eol || !info) {
        pa_threaded_mainloop_signal(query.loop, 0);
        return;
    }
    for (auto& source : query.sources) {
        if (info->description && info->monitor_source_name &&
            source.id == info->monitor_source_name) {
            source.description = info->description;
        }
    }
}

class PulseAudioCapture final : public IAudioCapture {
public:
    ~PulseAudioCapture() override { PulseAudioCapture::stop(); }

    Status start(const AudioSource& source, const AudioFormat& format, IAudioSink& sink) override {
        stop();
        connection_ = std::make_unique<PulseConnection>();
        if (const Status status = connection_->open(); !status) {
            return status;
        }
        sink_ = &sink;
        const LoopLock lock(connection_->loop());
        const auto device = resolveDevice(source);
        if (!device) {
            return device.error();
        }
        // The server performs resampling and channel mapping.
        const pa_sample_spec spec{PA_SAMPLE_FLOAT32NE,
                                  static_cast<std::uint32_t>(format.sampleRate),
                                  static_cast<std::uint8_t>(format.channels)};
        pa_proplist* properties = pa_proplist_new();
        pa_proplist_sets(properties, PA_PROP_MEDIA_ROLE, "production");
        stream_ = pa_stream_new_with_proplist(connection_->context(), "Recording", &spec, nullptr,
                                              properties);
        pa_proplist_free(properties);
        if (!stream_) {
            return connection_->failure("cannot create a record stream");
        }
        if (source.kind == AudioSourceKind::Application &&
            pa_stream_set_monitor_stream(stream_, source.streamIndex) < 0) {
            return connection_->failure("cannot monitor the application stream");
        }
        pa_stream_set_read_callback(stream_, onReadable, this);
        pa_stream_set_state_callback(stream_, onState, this);
        pa_buffer_attr attributes{};
        attributes.maxlength = UINT32_MAX;
        attributes.fragsize = static_cast<std::uint32_t>(pa_usec_to_bytes(kFragmentUsec, &spec));
        // DONT_MOVE for monitors: following a default-sink change would silently
        // switch what is being recorded.
        const auto flags = static_cast<pa_stream_flags_t>(
            PA_STREAM_ADJUST_LATENCY |
            (source.kind == AudioSourceKind::Microphone ? PA_STREAM_NOFLAGS : PA_STREAM_DONT_MOVE));
        if (pa_stream_connect_record(stream_, device->empty() ? nullptr : device->c_str(),
                                     &attributes, flags) < 0) {
            return connection_->failure("cannot connect the record stream");
        }
        for (;;) {
            const auto state = pa_stream_get_state(stream_);
            if (state == PA_STREAM_READY) {
                break;
            }
            if (!PA_STREAM_IS_GOOD(state)) {
                return connection_->failure("the audio device refused the stream");
            }
            pa_threaded_mainloop_wait(connection_->loop());
        }
        running_ = true;
        logInfo("audio.pulse", "audio capture started",
                {{"device", pa_stream_get_device_name(stream_)},
                 {"rate", std::to_string(format.sampleRate)}});
        return {};
    }

    void stop() override {
        if (!connection_) {
            return;
        }
        if (stream_) {
            const LoopLock lock(connection_->loop());
            running_ = false;
            pa_stream_set_read_callback(stream_, nullptr, nullptr);
            pa_stream_set_state_callback(stream_, nullptr, nullptr);
            pa_stream_disconnect(stream_);
            pa_stream_unref(stream_);
            stream_ = nullptr;
        }
        connection_.reset();
    }

private:
    /// Maps an AudioSource to a PulseAudio source name. \pre the loop is locked.
    Result<std::string> resolveDevice(const AudioSource& source) {
        Query query;
        query.loop = connection_->loop();
        if (source.kind == AudioSourceKind::Microphone) {
            return source.id == "default" ? std::string() : source.id;
        }
        if (source.kind == AudioSourceKind::Application) {
            const Status input = connection_->wait(pa_context_get_sink_input_info(
                connection_->context(), source.streamIndex, onSinkInput, &query));
            if (!input) {
                return input.error();
            }
            if (query.sinkOfInput == PA_INVALID_INDEX) {
                return Error(ErrorCode::AudioDeviceLost, "the application stopped playing audio");
            }
            const Status sink = connection_->wait(pa_context_get_sink_info_by_index(
                connection_->context(), query.sinkOfInput, onSink, &query));
            if (!sink) {
                return sink.error();
            }
            return query.monitor;
        }
        if (source.id != "default") {
            return source.id;
        }
        if (const Status server = connection_->wait(
                pa_context_get_server_info(connection_->context(), onServer, &query));
            !server) {
            return server.error();
        }
        if (query.defaultSink.empty()) {
            return Error(ErrorCode::AudioUnavailable, "the audio server has no default output");
        }
        return query.defaultSink + ".monitor";
    }

    static void onReadable(pa_stream* stream, std::size_t, void* data) {
        auto& self = *static_cast<PulseAudioCapture*>(data);
        while (pa_stream_readable_size(stream) > 0) {
            const void* samples = nullptr;
            std::size_t bytes = 0;
            if (pa_stream_peek(stream, &samples, &bytes) < 0 || bytes == 0) {
                return;
            }
            if (samples) {
                self.sink_->onSamples({static_cast<const float*>(samples), bytes / sizeof(float)});
            } else {
                // A hole in the stream: keep the timeline contiguous.
                const std::vector<float> silence(bytes / sizeof(float), 0.0F);
                self.sink_->onSamples(silence);
            }
            pa_stream_drop(stream);
        }
    }

    static void onState(pa_stream* stream, void* data) {
        auto& self = *static_cast<PulseAudioCapture*>(data);
        const auto state = pa_stream_get_state(stream);
        if (self.running_ && !PA_STREAM_IS_GOOD(state)) {
            self.running_ = false;
            self.sink_->onSourceLost(
                Error(ErrorCode::AudioDeviceLost, "the audio source disappeared"));
        }
        pa_threaded_mainloop_signal(self.connection_->loop(), 0);
    }

    std::unique_ptr<PulseConnection> connection_;
    pa_stream* stream_ = nullptr;
    IAudioSink* sink_ = nullptr;
    bool running_ = false; ///< Guarded by the event loop lock.
};

class PulseAudioBackend final : public IAudioBackend {
public:
    Result<std::string> serverDescription() override {
        PulseConnection connection;
        if (const Status status = connection.open(); !status) {
            return status.error();
        }
        Query query;
        query.loop = connection.loop();
        const LoopLock lock(connection.loop());
        if (const Status status =
                connection.wait(pa_context_get_server_info(connection.context(), onServer, &query));
            !status) {
            return status.error();
        }
        return query.server;
    }

    Result<std::vector<AudioSource>> sources() override {
        PulseConnection connection;
        if (const Status status = connection.open(); !status) {
            return status.error();
        }
        Query query;
        query.loop = connection.loop();
        const LoopLock lock(connection.loop());
        if (const Status status = connection.wait(
                pa_context_get_source_info_list(connection.context(), onSource, &query));
            !status) {
            return status.error();
        }
        if (const Status status = connection.wait(
                pa_context_get_sink_info_list(connection.context(), onSinkName, &query));
            !status) {
            return status.error();
        }
        if (const Status status = connection.wait(
                pa_context_get_sink_input_info_list(connection.context(), onSinkInput, &query));
            !status) {
            return status.error();
        }
        return std::move(query.sources);
    }

    std::unique_ptr<IAudioCapture> createCapture() override {
        return std::make_unique<PulseAudioCapture>();
    }
};

} // namespace

std::unique_ptr<IAudioBackend> createPulseAudioBackend() {
    return std::make_unique<PulseAudioBackend>();
}

} // namespace lcs
