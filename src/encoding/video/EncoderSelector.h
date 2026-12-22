// SPDX-License-Identifier: MIT
/// \file EncoderSelector.h
/// \brief Chooses a hardware or software encoder by actually trying candidates.
#pragma once

#include "encoding/video/GpuDetector.h"
#include "encoding/video/MediaWriter.h"

#include <functional>

namespace lcs {

struct EncoderCandidate {
    std::string name; ///< FFmpeg encoder name.
    HardwareMode technology = HardwareMode::SoftwareOnly;
};

/// Preference order for \p codec. VA-API comes first because it normally runs on the GPU that
/// drives the display; engines of the vendors follow, then Vulkan and boards, software is last.
[[nodiscard]] std::vector<EncoderCandidate> encoderCandidates(VideoCodec codec);

/// Selection policy, decoupled from FFmpeg through the injected probe.
class EncoderSelector {
public:
    /// Opens the encoder with the real parameters and encodes a test frame.
    using Probe = std::function<Status(const EncoderCandidate&, const VideoEncodingOptions&, Size)>;

    /// \param inventory excludes technologies whose hardware is absent without a slow test
    explicit EncoderSelector(Probe probe, GraphicsInventory inventory = {})
        : probe_(std::move(probe)), inventory_(std::move(inventory)) {}

    /// Tries candidates in order. An explicitly requested technology that fails
    /// falls back to software, and the attempt list records why.
    [[nodiscard]] Result<EncoderSelection> select(const VideoEncodingOptions& options,
                                                  Size outputSize) const;

private:
    Probe probe_;
    GraphicsInventory inventory_;
};

/// The production probe, implemented with libavcodec.
[[nodiscard]] EncoderSelector::Probe ffmpegEncoderProbe();

/// \return output dimensions for \p options, preserving nothing but evenness.
[[nodiscard]] Size outputSizeFor(const VideoEncodingOptions& options, Size source) noexcept;

} // namespace lcs
