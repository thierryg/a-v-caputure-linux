// SPDX-License-Identifier: MIT
/// \file AudioServer.h
/// \brief Audio backend choice stored in the settings.
#pragma once

#include <string_view>

namespace lcs {

enum class AudioServer {
    Automatic,  ///< The first one that answers, in the order below.
    PulseAudio, ///< PulseAudio, or PipeWire through pipewire-pulse.
    PipeWire,   ///< PipeWire with WirePlumber or another session manager.
    Jack,
    Alsa ///< No sound server.
};
[[nodiscard]] std::string_view toString(AudioServer server) noexcept;

} // namespace lcs
