// SPDX-License-Identifier: MIT
#include "encoding/video/EncoderSelector.h"

#include "core/Logger.h"

namespace lcs {

std::vector<EncoderCandidate> encoderCandidates(VideoCodec codec) {
    using enum HardwareMode;
    // FFmpeg names its hardware encoders "<codec>_<technology>". A name that a certain build
    // does not have costs nothing: the lookup fails at once.
    std::vector<EncoderCandidate> list;
    const auto hardware = [&list](const std::string& prefix,
                                  std::initializer_list<HardwareMode> technologies) {
        for (const auto technology : technologies) {
            const auto suffix =
                technology == V4l2 ? std::string_view("v4l2m2m") : toString(technology);
            list.push_back({prefix + "_" + std::string(suffix), technology});
        }
    };
    const auto software = [&list](std::initializer_list<const char*> names) {
        for (const char* name : names) {
            list.push_back({name, SoftwareOnly});
        }
    };
    switch (codec) {
    case VideoCodec::H264:
        hardware("h264",
                 {VaApi, Nvenc, QuickSync, Amf, Vulkan, V4l2, RockchipMpp, Jetson, OpenMax});
        software({"libx264", "libopenh264"});
        break;
    case VideoCodec::Hevc:
        hardware("hevc", {VaApi, Nvenc, QuickSync, Amf, Vulkan, V4l2, RockchipMpp, Jetson});
        software({"libx265"});
        break;
    case VideoCodec::Av1:
        hardware("av1", {VaApi, Nvenc, QuickSync, Amf, Vulkan});
        software({"libsvtav1", "libaom-av1"});
        break;
    case VideoCodec::Vp9:
        hardware("vp9", {VaApi, QuickSync});
        software({"libvpx-vp9"});
        break;
    case VideoCodec::Vp8:
        hardware("vp8", {VaApi, V4l2});
        software({"libvpx"});
        break;
    }
    return list;
}

Size outputSizeFor(const VideoEncodingOptions& options, Size source) noexcept {
    return evenSize({options.width > 0 ? options.width : source.width,
                     options.height > 0 ? options.height : source.height});
}

Result<EncoderSelection> EncoderSelector::select(const VideoEncodingOptions& options,
                                                 Size outputSize) const {
    EncoderSelection selection;
    for (const auto& candidate : encoderCandidates(options.videoCodec)) {
        const bool software = candidate.technology == HardwareMode::SoftwareOnly;
        EncoderAttempt attempt{candidate.name, candidate.technology, false, {}};
        if (!software && options.hardware != HardwareMode::Automatic &&
            options.hardware != candidate.technology) {
            attempt.reason = "excluded by the hardware acceleration setting";
        } else if (!software && options.pixelFormat != ChromaSubsampling::Yuv420) {
            attempt.reason = "hardware encoders are used for 4:2:0 only";
        } else if (const auto missing =
                       software ? std::nullopt
                                : whyUnusable(candidate.technology, inventory_, options.gpu)) {
            attempt.reason = *missing;
        } else if (const Status status = probe_(candidate, options, outputSize); !status) {
            attempt.reason = status.error().message();
        } else {
            attempt.accepted = true;
            attempt.reason = software ? "software encoder; no hardware candidate was usable"
                                      : "hardware encoder passed the test encode";
            if (software && options.hardware == HardwareMode::SoftwareOnly) {
                attempt.reason = "software encoding was requested";
            }
        }
        logInfo("encoding.select", attempt.accepted ? "encoder accepted" : "encoder rejected",
                {{"encoder", attempt.name}, {"reason", attempt.reason}});
        const bool accepted = attempt.accepted;
        selection.attempts.push_back(std::move(attempt));
        if (accepted) {
            selection.name = candidate.name;
            selection.technology = candidate.technology;
            return selection;
        }
    }
    std::string detail = "no usable " + std::string(toString(options.videoCodec)) + " encoder:";
    for (const auto& attempt : selection.attempts) {
        detail += " " + attempt.name + " (" + attempt.reason + ");";
    }
    return Error(ErrorCode::EncoderInitFailed, detail);
}

} // namespace lcs
