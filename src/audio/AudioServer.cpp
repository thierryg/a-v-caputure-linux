// SPDX-License-Identifier: MIT
#include "audio/AudioServer.h"

#include "core/Logger.h"

#include <algorithm>

namespace lcs {
namespace {

/// Proxy that looks for a reachable server on each use, so that a server that starts
/// later, or that is replaced while the program runs, is found without a restart.
class AutomaticAudioBackend final : public IAudioBackend {
public:
    explicit AutomaticAudioBackend(const std::vector<AudioServerFactory>& candidates) {
        for (const auto& candidate : candidates) {
            if (candidate.create) {
                backends_.push_back({candidate.server, candidate.create()});
            }
        }
    }

    Result<std::string> serverDescription() override {
        const auto found = find();
        return found ? (*found)->serverDescription() : found.error();
    }
    Result<std::vector<AudioSource>> sources() override {
        const auto found = find();
        return found ? (*found)->sources() : found.error();
    }
    std::unique_ptr<IAudioCapture> createCapture() override {
        return std::make_unique<Capture>(*this);
    }

private:
    struct Entry {
        AudioServer server;
        std::unique_ptr<IAudioBackend> backend;
    };

    class Capture final : public IAudioCapture {
    public:
        explicit Capture(AutomaticAudioBackend& owner) : owner_(owner) {}
        Status start(const AudioSource& source, const AudioFormat& format,
                     IAudioSink& sink) override {
            const auto found = owner_.find();
            if (!found) {
                return found.error();
            }
            capture_ = (*found)->createCapture();
            return capture_->start(source, format, sink);
        }
        void stop() override { capture_.reset(); }

    private:
        AutomaticAudioBackend& owner_;
        std::unique_ptr<IAudioCapture> capture_;
    };

    Result<IAudioBackend*> find() {
        std::string reasons;
        for (const auto& [server, backend] : backends_) {
            const auto description = backend->serverDescription();
            if (description) {
                logDebug("audio.select", "audio backend selected",
                         {{"backend", std::string(toString(server))}, {"server", *description}});
                return backend.get();
            }
            reasons += "; " + std::string(toString(server)) + ": " + description.error().message();
        }
        return Error(ErrorCode::AudioUnavailable, "no audio server is reachable" + reasons);
    }

    std::vector<Entry> backends_;
};

/// Stands in for a backend that was not compiled in, and says so.
class MissingAudioBackend final : public IAudioBackend {
public:
    explicit MissingAudioBackend(AudioServer server)
        : error_(ErrorCode::UnsupportedFeature,
                 "this build has no " + std::string(toString(server)) + " audio support") {}
    Result<std::string> serverDescription() override { return error_; }
    Result<std::vector<AudioSource>> sources() override { return error_; }
    std::unique_ptr<IAudioCapture> createCapture() override {
        class Capture final : public IAudioCapture {
        public:
            explicit Capture(Error error) : error_(std::move(error)) {}
            Status start(const AudioSource&, const AudioFormat&, IAudioSink&) override {
                return error_;
            }
            void stop() override {}

        private:
            Error error_;
        };
        return std::make_unique<Capture>(error_);
    }

private:
    Error error_;
};

} // namespace

std::vector<AudioServerFactory> audioServerFactories() {
    // The PulseAudio protocol comes first: PulseAudio and pipewire-pulse both speak it, and
    // it also converts formats. ALSA is last because it would open devices exclusively.
    return {{AudioServer::PulseAudio, createPulseAudioBackend},
#ifdef LCS_HAVE_PIPEWIRE
            {AudioServer::PipeWire, createPipeWireAudioBackend},
#else
            {AudioServer::PipeWire, nullptr},
#endif
#ifdef LCS_HAVE_JACK
            {AudioServer::Jack, createJackAudioBackend},
#else
            {AudioServer::Jack, nullptr},
#endif
#ifdef LCS_HAVE_ALSA
            {AudioServer::Alsa, createAlsaAudioBackend}
#else
            {AudioServer::Alsa, nullptr}
#endif
    };
}

std::unique_ptr<IAudioBackend>
selectAudioBackend(AudioServer preference, const std::vector<AudioServerFactory>& factories) {
    if (preference == AudioServer::Automatic) {
        return std::make_unique<AutomaticAudioBackend>(factories);
    }
    const auto it = std::find_if(factories.begin(), factories.end(),
                                 [&](const auto& f) { return f.server == preference; });
    if (it == factories.end() || !it->create) {
        return std::make_unique<MissingAudioBackend>(preference);
    }
    return it->create();
}

} // namespace lcs
