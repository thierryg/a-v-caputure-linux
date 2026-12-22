// SPDX-License-Identifier: MIT
/// \file AudioCapture.h
/// \brief Audio source abstraction, independent of the audio server.
#pragma once

#include "core/Result.h"

#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace lcs {

enum class AudioSourceKind {
    Microphone,   ///< A physical input.
    SystemOutput, ///< Monitor of an output device: everything that is played on it.
    Application   ///< The playback stream of one application.
};

struct AudioSource {
    AudioSourceKind kind = AudioSourceKind::Microphone;
    std::string id;                ///< Server-side name; "default" follows the server default.
    std::string description;       ///< Human-readable label provided by the server.
    std::uint32_t streamIndex = 0; ///< Playback stream index for Application sources.
};

struct AudioFormat {
    int sampleRate = 48000;
    int channels = 2;
};

/// Receives interleaved float samples on a server-owned thread. Must not block.
class IAudioSink {
public:
    virtual ~IAudioSink() = default;
    virtual void onSamples(std::span<const float> interleaved) = 0;
    /// Called at most once when the source disappears; no samples follow.
    virtual void onSourceLost(const Error& error) = 0;
};

/// One running capture. Destruction stops it and guarantees no further callbacks.
class IAudioCapture {
public:
    virtual ~IAudioCapture() = default;
    [[nodiscard]] virtual Status start(const AudioSource& source, const AudioFormat& format,
                                       IAudioSink& sink) = 0;
    virtual void stop() = 0;
};

/// Abstract factory for one audio server.
class IAudioBackend {
public:
    virtual ~IAudioBackend() = default;
    /// Server name and version, e.g. "PulseAudio (on PipeWire 1.0.5) 15.0.0".
    [[nodiscard]] virtual Result<std::string> serverDescription() = 0;
    [[nodiscard]] virtual Result<std::vector<AudioSource>> sources() = 0;
    [[nodiscard]] virtual std::unique_ptr<IAudioCapture> createCapture() = 0;
};

/// PulseAudio protocol client. Works with PulseAudio and with pipewire-pulse.
[[nodiscard]] std::unique_ptr<IAudioBackend> createPulseAudioBackend();

} // namespace lcs
