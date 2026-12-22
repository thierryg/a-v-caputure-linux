// SPDX-License-Identifier: MIT
#include "application/JobFactory.h"

#include "configuration/SettingsStore.h"

namespace lcs {
namespace {

constexpr std::uint64_t kMebibyte = 1024ULL * 1024;

float gain(int percent) {
    return static_cast<float>(percent) / 100.0F;
}

} // namespace

ImageCaptureRequest makeImageRequest(const Settings& settings, const CaptureTarget& target) {
    return {target, settings.capture.cursorInImages, settings.capture.windowDecorations};
}

OutputPolicy makeImagePolicy(const Settings& settings) {
    OutputPolicy policy;
    policy.directory = imageDirectory(settings);
    policy.filenamePattern = settings.general.filenamePattern;
    return policy;
}

RecordingConfig makeRecordingConfig(const Settings& settings, const CaptureTarget& target,
                                    const std::vector<AudioSource>& applications) {
    RecordingConfig config;
    config.capture = {target, settings.video.encoding.framesPerSecond,
                      settings.capture.cursorInVideos, settings.capture.windowDecorations,
                      settings.capture.highlightClicks};
    config.encoding = settings.video.encoding;
    if (settings.video.recordMicrophone) {
        config.audio.push_back(
            {{AudioSourceKind::Microphone, settings.video.microphone, "microphone", 0},
             gain(settings.video.microphoneGainPercent)});
    }
    if (settings.video.recordSystemAudio) {
        config.audio.push_back(
            {{AudioSourceKind::SystemOutput, settings.video.systemAudio, "system audio", 0},
             gain(settings.video.systemGainPercent)});
    }
    for (const auto& application : applications) {
        config.audio.push_back({application, 1.0F});
    }
    config.audioOffset = std::chrono::milliseconds(settings.video.audioOffsetMs);
    config.audioBuffer = std::chrono::milliseconds(settings.performance.audioBufferMs);
    config.maximumDuration = std::chrono::seconds(settings.video.stopAfterSeconds);
    config.maximumBytes = static_cast<std::uint64_t>(settings.video.stopAfterMegabytes) * kMebibyte;
    config.output.directory = videoDirectory(settings);
    config.output.filenamePattern = settings.general.filenamePattern;
    config.output.minimumFreeBytes =
        static_cast<std::uint64_t>(settings.performance.minimumFreeMegabytes) * kMebibyte;
    return config;
}

} // namespace lcs
