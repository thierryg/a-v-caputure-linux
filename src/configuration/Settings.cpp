// SPDX-License-Identifier: MIT
#include "configuration/Settings.h"

#include "core/Logger.h"
#include "domain/OutputPath.h"

#include <algorithm>
#include <array>

namespace lcs {

template <>
std::span<const Theme> allValues<Theme>() noexcept {
    static constexpr std::array values{Theme::System, Theme::Light, Theme::Dark};
    return values;
}
template <>
std::span<const CaptureMode> allValues<CaptureMode>() noexcept {
    static constexpr std::array values{CaptureMode::Image, CaptureMode::Video};
    return values;
}
template <>
std::span<const PostAction> allValues<PostAction>() noexcept {
    static constexpr std::array values{PostAction::None, PostAction::OpenFile,
                                       PostAction::OpenFolder};
    return values;
}
template <>
std::span<const TargetKind> allValues<TargetKind>() noexcept {
    static constexpr std::array values{TargetKind::Desktop, TargetKind::Monitor, TargetKind::Region,
                                       TargetKind::Window, TargetKind::ActiveWindow};
    return values;
}

template <>
std::span<const AudioServer> allValues<AudioServer>() noexcept {
    using enum AudioServer;
    static constexpr std::array values{Automatic, PulseAudio, PipeWire, Jack, Alsa};
    return values;
}
template <>
std::span<const BackendPreference> allValues<BackendPreference>() noexcept {
    using enum BackendPreference;
    static constexpr std::array values{Automatic, X11, Portal, WaylandNative, XWayland};
    return values;
}

std::string_view toString(Theme v) noexcept {
    switch (v) {
    case Theme::System:
        return "system";
    case Theme::Light:
        return "light";
    case Theme::Dark:
        return "dark";
    }
    return "system";
}
std::string_view toString(CaptureMode v) noexcept {
    return v == CaptureMode::Video ? "video" : "image";
}
std::string_view toString(PostAction v) noexcept {
    switch (v) {
    case PostAction::None:
        return "none";
    case PostAction::OpenFile:
        return "open-file";
    case PostAction::OpenFolder:
        return "open-folder";
    }
    return "none";
}

std::vector<std::string> Settings::sanitize() {
    std::vector<std::string> notes;
    const auto clamp = [&notes](const char* name, int& value, int low, int high) {
        const int fixed = std::clamp(value, low, high);
        if (fixed != value) {
            notes.push_back(std::string(name) + ": " + std::to_string(value) + " -> " +
                            std::to_string(fixed));
            value = fixed;
        }
    };
    auto& ie = image.encoding;
    clamp("image.pngCompression", ie.pngCompression, 0, 9);
    clamp("image.jpegQuality", ie.jpegQuality, 1, 100);
    clamp("image.webpQuality", ie.webpQuality, 0, 100);
    clamp("image.webpEffort", ie.webpEffort, 0, 6);
    clamp("image.avifQuality", ie.avifQuality, 0, 100);
    clamp("image.avifSpeed", ie.avifSpeed, 0, 10);
    auto& ve = video.encoding;
    clamp("video.width", ve.width, 0, 16384);
    clamp("video.height", ve.height, 0, 16384);
    clamp("video.framesPerSecond", ve.framesPerSecond, 1, 240);
    clamp("video.quality", ve.quality, 0, 63);
    clamp("video.videoBitrateKbps", ve.videoBitrateKbps, 100, 500000);
    clamp("video.gopSize", ve.gopSize, 0, 6000);
    clamp("video.threads", ve.threads, 0, 256);
    clamp("video.audioBitrateKbps", ve.audioBitrateKbps, 16, 1024);
    clamp("video.audioSampleRate", ve.audioSampleRate, 8000, 192000);
    clamp("video.audioChannels", ve.audioChannels, 1, 2);
    clamp("video.microphoneGainPercent", video.microphoneGainPercent, 0, 400);
    clamp("video.systemGainPercent", video.systemGainPercent, 0, 400);
    clamp("video.audioOffsetMs", video.audioOffsetMs, -2000, 2000);
    clamp("video.stopAfterSeconds", video.stopAfterSeconds, 0, 86400);
    clamp("video.stopAfterMegabytes", video.stopAfterMegabytes, 0, 10'000'000);
    clamp("capture.delaySeconds", capture.delaySeconds, 0, 60);
    clamp("capture.countdownSeconds", capture.countdownSeconds, 0, 60);
    clamp("performance.audioBufferMs", performance.audioBufferMs, 40, 1000);
    clamp("performance.minimumFreeMegabytes", performance.minimumFreeMegabytes, 16, 1'000'000);

    if (!ve.validate()) {
        // Prefer the container: codecs are replaced by ones it can store.
        const auto firstCompatible = [&ve](auto current) {
            using Codec = decltype(current);
            if (isCompatible(ve.container, current)) {
                return current;
            }
            for (const Codec codec : allValues<Codec>()) {
                if (isCompatible(ve.container, codec)) {
                    return codec;
                }
            }
            return current;
        };
        ve.videoCodec = firstCompatible(ve.videoCodec);
        ve.audioCodec = firstCompatible(ve.audioCodec);
        if (ve.audioCodec == AudioCodec::Opus && ve.audioSampleRate == 44100) {
            ve.audioSampleRate = 48000;
        }
        notes.emplace_back("video: replaced codecs that the container cannot store");
    }
    if (!validateFilenamePattern(general.filenamePattern)) {
        notes.emplace_back("general.filenamePattern: restored the default");
        general.filenamePattern = General{}.filenamePattern;
    }
    if (!parseLogLevel(diagnostics.logLevel)) {
        notes.emplace_back("diagnostics.logLevel: restored the default");
        diagnostics.logLevel = Diagnostics{}.logLevel;
    }
    return notes;
}

} // namespace lcs
