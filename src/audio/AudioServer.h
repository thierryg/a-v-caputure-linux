// SPDX-License-Identifier: MIT
/// \file AudioServer.h
/// \brief Choice between the audio backends (Strategy + Abstract Factory).
#pragma once

#include "audio/AudioCapture.h"
#include "domain/AudioServer.h"

#include <functional>
#include <memory>
#include <vector>

namespace lcs {

struct AudioServerFactory {
    AudioServer server;
    std::function<std::unique_ptr<IAudioBackend>()> create; ///< Empty = not compiled in.
};

/// The backends of this build, in the order in which "auto" tries them.
[[nodiscard]] std::vector<AudioServerFactory> audioServerFactories();

/// \return a backend that is never null. With Automatic, the first reachable server is used;
/// an explicit choice never falls back, and reports why it does not work.
[[nodiscard]] std::unique_ptr<IAudioBackend>
selectAudioBackend(AudioServer preference, const std::vector<AudioServerFactory>& factories);

/// Native PipeWire client. Needs a session manager such as WirePlumber, but no pipewire-pulse.
[[nodiscard]] std::unique_ptr<IAudioBackend> createPipeWireAudioBackend();
/// JACK 1, JACK 2, and the JACK library of PipeWire. Never starts a server.
[[nodiscard]] std::unique_ptr<IAudioBackend> createJackAudioBackend();
/// Direct device access for systems without a sound server.
[[nodiscard]] std::unique_ptr<IAudioBackend> createAlsaAudioBackend();

} // namespace lcs
