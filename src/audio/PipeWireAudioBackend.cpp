// SPDX-License-Identifier: MIT
#include "audio/AudioServer.h"
#include "core/Logger.h"
#include "core/ProjectInfo.h"

#include <array>
#include <cstring>
#include <map>
#include <optional>
// PipeWire's C headers use C-style casts and pedantic extensions.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wpedantic"
#pragma GCC diagnostic ignored "-Wold-style-cast"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#include <pipewire/pipewire.h>
#include <spa/param/audio/format-utils.h>
#pragma GCC diagnostic pop
// The method macros of PipeWire expand to C-style casts at the place of use.
#pragma GCC diagnostic ignored "-Wold-style-cast"
#pragma GCC diagnostic ignored "-Wpedantic"

namespace lcs {
namespace {

constexpr int kTimeoutSeconds = 3;
constexpr int kLinkTimeoutSeconds = 10; ///< The session manager may be slow on a busy computer.
constexpr std::uint32_t kPodBufferBytes = 1024;

struct LoopDeleter {
    void operator()(pw_thread_loop* loop) const noexcept { pw_thread_loop_destroy(loop); }
};
class LoopLock {
public:
    explicit LoopLock(pw_thread_loop* loop) : loop_(loop) { pw_thread_loop_lock(loop_); }
    ~LoopLock() { pw_thread_loop_unlock(loop_); }
    LoopLock(const LoopLock&) = delete;
    LoopLock& operator=(const LoopLock&) = delete;

private:
    pw_thread_loop* loop_;
};

struct Node {
    AudioSource source;
    std::string serial; ///< object.serial, or empty before PipeWire 0.3.40.
};

/// A connection with a snapshot of the audio nodes.
class PipeWireConnection {
public:
    PipeWireConnection() { pw_init(nullptr, nullptr); }
    ~PipeWireConnection() {
        if (loop_) {
            pw_thread_loop_stop(loop_.get());
        }
        if (registry_) {
            spa_hook_remove(&registryListener_);
            pw_proxy_destroy(reinterpret_cast<pw_proxy*>(registry_));
        }
        if (core_) {
            spa_hook_remove(&coreListener_);
            pw_core_disconnect(core_);
        }
        if (context_) {
            pw_context_destroy(context_);
        }
        loop_.reset();
        pw_deinit();
    }
    PipeWireConnection(const PipeWireConnection&) = delete;
    PipeWireConnection& operator=(const PipeWireConnection&) = delete;

    /// Connects and waits until every existing object was announced.
    Status open() {
        loop_.reset(pw_thread_loop_new("lcs-audio", nullptr));
        context_ =
            loop_ ? pw_context_new(pw_thread_loop_get_loop(loop_.get()), nullptr, 0) : nullptr;
        if (!context_ || pw_thread_loop_start(loop_.get()) < 0) {
            return Error(ErrorCode::AudioUnavailable, "cannot start the PipeWire loop");
        }
        const LoopLock lock(loop_.get());
        core_ = pw_context_connect(context_, nullptr, 0);
        if (!core_) {
            return Error(ErrorCode::AudioUnavailable, "cannot connect to PipeWire");
        }
        static const pw_core_events coreEvents = [] {
            pw_core_events events{};
            events.version = PW_VERSION_CORE_EVENTS;
            events.info = [](void* self, const pw_core_info* info) {
                static_cast<PipeWireConnection*>(self)->version_ =
                    info->version ? info->version : "?";
            };
            events.done = [](void* self, std::uint32_t, int) {
                auto& connection = *static_cast<PipeWireConnection*>(self);
                connection.synchronized_ = true;
                pw_thread_loop_signal(connection.loop_.get(), false);
            };
            events.error = [](void* self, std::uint32_t id, int, int, const char* message) {
                auto& connection = *static_cast<PipeWireConnection*>(self);
                if (id == PW_ID_CORE) {
                    connection.failure_ = message ? message : "connection lost";
                    pw_thread_loop_signal(connection.loop_.get(), false);
                }
            };
            return events;
        }();
        static const pw_registry_events registryEvents = [] {
            pw_registry_events events{};
            events.version = PW_VERSION_REGISTRY_EVENTS;
            events.global = [](void* self, std::uint32_t id, std::uint32_t, const char* type,
                               std::uint32_t, const spa_dict* properties) {
                static_cast<PipeWireConnection*>(self)->onGlobal(id, type, properties);
            };
            return events;
        }();
        pw_core_add_listener(core_, &coreListener_, &coreEvents, this);
        registry_ = pw_core_get_registry(core_, PW_VERSION_REGISTRY, 0);
        pw_registry_add_listener(registry_, &registryListener_, &registryEvents, this);
        // The first round trip delivers the registry, so its answer marks the end of the list.
        pw_core_sync(core_, PW_ID_CORE, 0);
        while (!synchronized_ && failure_.empty()) {
            if (pw_thread_loop_timed_wait(loop_.get(), kTimeoutSeconds) != 0) {
                return Error(ErrorCode::Timeout, "PipeWire does not answer");
            }
        }
        if (!failure_.empty()) {
            return Error(ErrorCode::AudioUnavailable, "PipeWire: " + failure_);
        }
        return {};
    }

    [[nodiscard]] const std::map<std::uint32_t, Node>& nodes() const { return nodes_; }
    [[nodiscard]] const std::string& version() const { return version_; }
    [[nodiscard]] pw_thread_loop* loop() const { return loop_.get(); }
    [[nodiscard]] pw_core* core() const { return core_; }

private:
    void onGlobal(std::uint32_t id, const char* type, const spa_dict* properties) {
        if (!properties || std::strcmp(type, PW_TYPE_INTERFACE_Node) != 0) {
            return;
        }
        const auto get = [properties](const char* key) -> std::string {
            const char* value = spa_dict_lookup(properties, key);
            return value ? value : "";
        };
        const std::string mediaClass = get(PW_KEY_MEDIA_CLASS);
        const auto label = [&](std::initializer_list<const char*> keys) {
            for (const char* key : keys) {
                if (std::string value = get(key); !value.empty()) {
                    return value;
                }
            }
            return "node " + std::to_string(id);
        };
        Node node;
        node.serial = get("object.serial");
        node.source.streamIndex = id;
        if (mediaClass.starts_with("Audio/Source") || mediaClass == "Audio/Duplex") {
            node.source.kind = AudioSourceKind::Microphone;
        } else if (mediaClass == "Audio/Sink") {
            node.source.kind = AudioSourceKind::SystemOutput;
        } else if (mediaClass == "Stream/Output/Audio") {
            node.source.kind = AudioSourceKind::Application;
            node.source.id = "stream:" + std::to_string(id);
            node.source.description =
                label({PW_KEY_APP_NAME, PW_KEY_NODE_DESCRIPTION, PW_KEY_NODE_NAME});
            nodes_.emplace(id, std::move(node));
            return;
        } else {
            return;
        }
        node.source.id = get(PW_KEY_NODE_NAME);
        node.source.description =
            label({PW_KEY_NODE_DESCRIPTION, PW_KEY_NODE_NICK, PW_KEY_NODE_NAME});
        nodes_.emplace(id, std::move(node));
    }

    std::unique_ptr<pw_thread_loop, LoopDeleter> loop_;
    pw_context* context_ = nullptr;
    pw_core* core_ = nullptr;
    pw_registry* registry_ = nullptr;
    spa_hook coreListener_{};
    spa_hook registryListener_{};
    std::map<std::uint32_t, Node> nodes_;
    std::string version_;
    std::string failure_;
    bool synchronized_ = false;
};

class PipeWireAudioCapture final : public IAudioCapture {
public:
    ~PipeWireAudioCapture() override { PipeWireAudioCapture::stop(); }

    Status start(const AudioSource& source, const AudioFormat& format, IAudioSink& sink) override {
        stop();
        connection_ = std::make_unique<PipeWireConnection>();
        if (const Status status = connection_->open(); !status) {
            return status;
        }
        sink_ = &sink;
        channels_ = static_cast<std::size_t>(format.channels);
        const Node* target = nullptr;
        if (source.id != "default") {
            for (const auto& [id, node] : connection_->nodes()) {
                if (node.source.kind == source.kind && node.source.id == source.id) {
                    target = &node;
                }
            }
            if (!target) {
                return Error(ErrorCode::AudioDeviceLost,
                             "the audio source '" + source.id + "' does not exist");
            }
        }
        pw_properties* properties = pw_properties_new(
            PW_KEY_MEDIA_TYPE, "Audio", PW_KEY_MEDIA_CATEGORY, "Capture", PW_KEY_MEDIA_ROLE,
            "Production", PW_KEY_NODE_LATENCY, "960/48000", nullptr);
        if (source.kind == AudioSourceKind::SystemOutput) {
            pw_properties_set(properties, "stream.capture.sink", "true");
        }
        std::uint32_t targetId = PW_ID_ANY;
        if (target) {
            // "target.object" is understood since 0.3.44; the id argument by older versions.
            targetId = target->source.streamIndex;
            pw_properties_set(
                properties, "target.object",
                (target->serial.empty() ? target->source.id : target->serial).c_str());
            pw_properties_set(properties, "node.dont-reconnect", "true");
        }
        const LoopLock lock(connection_->loop());
        stream_ = pw_stream_new(connection_->core(), project::kName, properties);
        if (!stream_) {
            return Error(ErrorCode::AudioUnavailable, "cannot create a PipeWire audio stream");
        }
        pw_stream_add_listener(stream_, &listener_, &kEvents, this);

        std::array<std::uint8_t, kPodBufferBytes> storage{};
        spa_pod_builder builder = SPA_POD_BUILDER_INIT(storage.data(), kPodBufferBytes);
        spa_audio_info_raw info{};
        info.format = SPA_AUDIO_FORMAT_F32;
        info.rate = static_cast<std::uint32_t>(format.sampleRate);
        info.channels = static_cast<std::uint32_t>(format.channels);
        if (format.channels == 1) {
            info.position[0] = SPA_AUDIO_CHANNEL_MONO;
        } else {
            info.position[0] = SPA_AUDIO_CHANNEL_FL;
            info.position[1] = SPA_AUDIO_CHANNEL_FR;
        }
        const spa_pod* parameters =
            spa_format_audio_raw_build(&builder, SPA_PARAM_EnumFormat, &info);
        const auto flags = static_cast<pw_stream_flags>(
            PW_STREAM_FLAG_AUTOCONNECT | PW_STREAM_FLAG_MAP_BUFFERS |
            (target ? PW_STREAM_FLAG_DONT_RECONNECT : PW_STREAM_FLAG_NONE));
        if (pw_stream_connect(stream_, PW_DIRECTION_INPUT, targetId, flags, &parameters, 1) < 0) {
            return Error(ErrorCode::AudioUnavailable, "cannot connect the PipeWire audio stream");
        }
        while (!running_ && !failure_) {
            if (pw_thread_loop_timed_wait(connection_->loop(), kLinkTimeoutSeconds) != 0) {
                return Error(ErrorCode::Timeout,
                             "PipeWire did not link the audio stream; is a session manager such as "
                             "WirePlumber running?");
            }
        }
        if (failure_) {
            return *failure_;
        }
        logInfo("audio.pipewire", "audio capture started",
                {{"source", source.id}, {"rate", std::to_string(format.sampleRate)}});
        return {};
    }

    void stop() override {
        if (connection_ && stream_) {
            const LoopLock lock(connection_->loop());
            spa_hook_remove(&listener_);
            pw_stream_destroy(stream_);
            stream_ = nullptr;
        }
        connection_.reset();
        running_ = false;
        failure_.reset();
    }

private:
    void onStateChanged(pw_stream_state state, const char* error) {
        if (state == PW_STREAM_STATE_STREAMING) {
            running_ = true;
        } else if (state == PW_STREAM_STATE_ERROR ||
                   (running_ && state == PW_STREAM_STATE_UNCONNECTED)) {
            fail(error ? error : "the stream was disconnected");
        } else if (running_ && state == PW_STREAM_STATE_PAUSED && !failure_) {
            // Nodes pause when nothing plays; the mixer fills the gap with silence.
            logDebug("audio.pipewire", "stream paused");
        }
        pw_thread_loop_signal(connection_->loop(), false);
    }
    void fail(const std::string& reason) {
        if (failure_) {
            return;
        }
        failure_ = Error(running_ ? ErrorCode::AudioDeviceLost : ErrorCode::AudioUnavailable,
                         "PipeWire: " + reason);
        if (running_) {
            sink_->onSourceLost(*failure_);
        }
    }
    void onProcess() {
        while (pw_buffer* buffer = pw_stream_dequeue_buffer(stream_)) {
            const spa_data& data = buffer->buffer->datas[0];
            if (data.data && data.chunk && !failure_) {
                const std::uint32_t offset = std::min(data.chunk->offset, data.maxsize);
                const std::uint32_t bytes = std::min(data.chunk->size, data.maxsize - offset);
                const std::size_t samples = bytes / sizeof(float) / channels_ * channels_;
                // The stream was negotiated as 32-bit float samples.
                // cppcheck-suppress invalidPointerCast
                const auto* first = reinterpret_cast<const float*>(
                    static_cast<const std::uint8_t*>(data.data) + offset);
                sink_->onSamples({first, samples});
            }
            pw_stream_queue_buffer(stream_, buffer);
        }
    }

    static const pw_stream_events kEvents;

    std::unique_ptr<PipeWireConnection> connection_;
    pw_stream* stream_ = nullptr;
    spa_hook listener_{};
    IAudioSink* sink_ = nullptr;
    std::size_t channels_ = 2;
    bool running_ = false; ///< Guarded by the loop lock, like failure_.
    std::optional<Error> failure_;
};

const pw_stream_events PipeWireAudioCapture::kEvents = [] {
    pw_stream_events events{};
    events.version = PW_VERSION_STREAM_EVENTS;
    events.state_changed = [](void* self, pw_stream_state, pw_stream_state state,
                              const char* error) {
        static_cast<PipeWireAudioCapture*>(self)->onStateChanged(state, error);
    };
    events.process = [](void* self) { static_cast<PipeWireAudioCapture*>(self)->onProcess(); };
    return events;
}();

class PipeWireAudioBackend final : public IAudioBackend {
public:
    Result<std::string> serverDescription() override {
        PipeWireConnection connection;
        if (const Status status = connection.open(); !status) {
            return status.error();
        }
        // pw_core_info arrives before the synchronization, so the version is known here.
        return "PipeWire " + connection.version();
    }
    Result<std::vector<AudioSource>> sources() override {
        PipeWireConnection connection;
        if (const Status status = connection.open(); !status) {
            return status.error();
        }
        const LoopLock lock(connection.loop());
        std::vector<AudioSource> sources;
        for (const auto& [id, node] : connection.nodes()) {
            sources.push_back(node.source);
        }
        return sources;
    }
    std::unique_ptr<IAudioCapture> createCapture() override {
        return std::make_unique<PipeWireAudioCapture>();
    }
};

} // namespace

std::unique_ptr<IAudioBackend> createPipeWireAudioBackend() {
    return std::make_unique<PipeWireAudioBackend>();
}

} // namespace lcs
