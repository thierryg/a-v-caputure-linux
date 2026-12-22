// SPDX-License-Identifier: MIT
/// \file Settings.h
/// \brief Typed application configuration.
#pragma once

#include "domain/AudioServer.h"
#include "domain/Capture.h"
#include "domain/MediaFormats.h"

#include <map>
#include <string>
#include <vector>

namespace lcs {

enum class Theme { System, Light, Dark };
enum class CaptureMode { Image, Video };
enum class PostAction { None, OpenFile, OpenFolder };

[[nodiscard]] std::string_view toString(Theme v) noexcept;
[[nodiscard]] std::string_view toString(CaptureMode v) noexcept;
[[nodiscard]] std::string_view toString(PostAction v) noexcept;

/// Default values double as the documented defaults (docs/CONFIGURATION.md).
struct Settings {
    struct General {
        std::string language; ///< ISO 639-1 code; empty follows the system locale.
        Theme theme = Theme::System;
        CaptureMode defaultMode = CaptureMode::Image;
        std::string filenamePattern = "Capture_{date}_{time}";
        bool confirmOverwrite = true;
        bool notifications = true;
        bool trayEnabled = false;
        bool operator==(const General&) const = default;
    } general;

    struct Image {
        std::string directory; ///< Empty = XDG pictures directory + "/Screenshots".
        ImageEncodingOptions encoding;
        bool copyToClipboard = false;
        PostAction postAction = PostAction::None;
    } image;

    struct Video {
        std::string directory; ///< Empty = XDG videos directory + "/Captures".
        VideoEncodingOptions encoding;
        bool recordMicrophone = false;
        std::string microphone = "default";
        bool recordSystemAudio = true;
        std::string systemAudio = "default";
        int microphoneGainPercent = 100;
        int systemGainPercent = 100;
        int audioOffsetMs = 0;
        int stopAfterSeconds = 0;
        int stopAfterMegabytes = 0;
    } video;

    struct Capture {
        BackendPreference backend = BackendPreference::Automatic; ///< Applied at startup.
        TargetKind target = TargetKind::Desktop;
        std::string monitor;                              ///< Empty = primary.
        AudioServer audioServer = AudioServer::Automatic; ///< Applied at startup.
        bool cursorInImages = false;
        bool cursorInVideos = true;
        bool highlightClicks = false;
        bool windowDecorations = true;
        bool hideMainWindow = true;
        int delaySeconds = 0;
        int countdownSeconds = 3; ///< Before a recording.
    } capture;

    struct Performance {
        int audioBufferMs = 120;
        int minimumFreeMegabytes = 256;
    } performance;

    struct Diagnostics {
        std::string logLevel = "INFO";
        bool logToFile = false;
        bool logToSyslog = true; ///< journald or /var/log, see docs/CONFIGURATION.md.
    } diagnostics;

    struct Shortcuts {
        bool enabled = false; ///< In-process registration; see docs/DESKTOP_INTEGRATION.md.
        /// Action identifier → portable key sequence.
        std::map<std::string, std::string> bindings{{"capture-menu", "Print"},
                                                    {"capture-default", ""},
                                                    {"capture-region", "Shift+Print"},
                                                    {"capture-window", "Ctrl+Print"},
                                                    {"capture-active-window", "Alt+Print"},
                                                    {"record-toggle", "Meta+Shift+R"}};
    } shortcuts;

    /// Clamps out-of-range numbers and repairs invalid combinations.
    /// \return a description of each correction, for logging.
    std::vector<std::string> sanitize();
};

/// Visits every scalar setting as (section, key, value). Serialization,
/// deserialization, and documentation checks share this single list.
template <typename SettingsType, typename Visitor>
void visitSettings(SettingsType& s, Visitor&& v) {
    v("general", "language", s.general.language);
    v("general", "theme", s.general.theme);
    v("general", "defaultMode", s.general.defaultMode);
    v("general", "filenamePattern", s.general.filenamePattern);
    v("general", "confirmOverwrite", s.general.confirmOverwrite);
    v("general", "notifications", s.general.notifications);
    v("general", "trayEnabled", s.general.trayEnabled);

    auto& ie = s.image.encoding;
    v("image", "directory", s.image.directory);
    v("image", "format", ie.format);
    v("image", "pngCompression", ie.pngCompression);
    v("image", "pngStrategy", ie.pngStrategy);
    v("image", "jpegQuality", ie.jpegQuality);
    v("image", "jpegSubsampling", ie.jpegSubsampling);
    v("image", "jpegProgressive", ie.jpegProgressive);
    v("image", "webpQuality", ie.webpQuality);
    v("image", "webpLossless", ie.webpLossless);
    v("image", "webpEffort", ie.webpEffort);
    v("image", "tiffCompression", ie.tiffCompression);
    v("image", "avifQuality", ie.avifQuality);
    v("image", "avifSpeed", ie.avifSpeed);
    v("image", "embedMetadata", ie.embedMetadata);
    v("image", "copyToClipboard", s.image.copyToClipboard);
    v("image", "postAction", s.image.postAction);

    auto& ve = s.video.encoding;
    v("video", "directory", s.video.directory);
    v("video", "container", ve.container);
    v("video", "videoCodec", ve.videoCodec);
    v("video", "audioCodec", ve.audioCodec);
    v("video", "hardware", ve.hardware);
    v("video", "gpu", ve.gpu);
    v("video", "width", ve.width);
    v("video", "height", ve.height);
    v("video", "framesPerSecond", ve.framesPerSecond);
    v("video", "rateControl", ve.rateControl);
    v("video", "quality", ve.quality);
    v("video", "videoBitrateKbps", ve.videoBitrateKbps);
    v("video", "preset", ve.preset);
    v("video", "profile", ve.profile);
    v("video", "pixelFormat", ve.pixelFormat);
    v("video", "colorSpace", ve.colorSpace);
    v("video", "colorRange", ve.colorRange);
    v("video", "gopSize", ve.gopSize);
    v("video", "threads", ve.threads);
    v("video", "audioBitrateKbps", ve.audioBitrateKbps);
    v("video", "audioSampleRate", ve.audioSampleRate);
    v("video", "audioChannels", ve.audioChannels);
    v("video", "fastStart", ve.fastStart);
    v("video", "recordMicrophone", s.video.recordMicrophone);
    v("video", "microphone", s.video.microphone);
    v("video", "recordSystemAudio", s.video.recordSystemAudio);
    v("video", "systemAudio", s.video.systemAudio);
    v("video", "microphoneGainPercent", s.video.microphoneGainPercent);
    v("video", "systemGainPercent", s.video.systemGainPercent);
    v("video", "audioOffsetMs", s.video.audioOffsetMs);
    v("video", "stopAfterSeconds", s.video.stopAfterSeconds);
    v("video", "stopAfterMegabytes", s.video.stopAfterMegabytes);

    v("capture", "backend", s.capture.backend);
    v("capture", "audioServer", s.capture.audioServer);
    v("capture", "target", s.capture.target);
    v("capture", "monitor", s.capture.monitor);
    v("capture", "cursorInImages", s.capture.cursorInImages);
    v("capture", "cursorInVideos", s.capture.cursorInVideos);
    v("capture", "highlightClicks", s.capture.highlightClicks);
    v("capture", "windowDecorations", s.capture.windowDecorations);
    v("capture", "hideMainWindow", s.capture.hideMainWindow);
    v("capture", "delaySeconds", s.capture.delaySeconds);
    v("capture", "countdownSeconds", s.capture.countdownSeconds);

    v("performance", "audioBufferMs", s.performance.audioBufferMs);
    v("performance", "minimumFreeMegabytes", s.performance.minimumFreeMegabytes);
    v("diagnostics", "logLevel", s.diagnostics.logLevel);
    v("diagnostics", "logToFile", s.diagnostics.logToFile);
    v("diagnostics", "logToSyslog", s.diagnostics.logToSyslog);
    v("shortcuts", "enabled", s.shortcuts.enabled);
}

} // namespace lcs
