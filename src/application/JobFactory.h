// SPDX-License-Identifier: MIT
/// \file JobFactory.h
/// \brief Builds use-case requests from Settings, shared by the GUI and the CLI.
#pragma once

#include "application/RecordingSession.h"
#include "configuration/Settings.h"

namespace lcs {

[[nodiscard]] ImageCaptureRequest makeImageRequest(const Settings& settings,
                                                   const CaptureTarget& target);
[[nodiscard]] OutputPolicy makeImagePolicy(const Settings& settings);
/// \param applications playback streams to record in addition to the configured devices.
[[nodiscard]] RecordingConfig
makeRecordingConfig(const Settings& settings, const CaptureTarget& target,
                    const std::vector<AudioSource>& applications = {});

} // namespace lcs
