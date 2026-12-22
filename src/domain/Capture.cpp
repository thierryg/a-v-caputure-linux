// SPDX-License-Identifier: MIT
#include "domain/Capture.h"

#include "domain/AudioServer.h"

namespace lcs {

std::string_view toString(TargetKind kind) noexcept {
    switch (kind) {
    case TargetKind::Desktop:
        return "desktop";
    case TargetKind::Monitor:
        return "monitor";
    case TargetKind::Region:
        return "region";
    case TargetKind::Window:
        return "window";
    case TargetKind::ActiveWindow:
        return "active-window";
    }
    return "desktop";
}

std::string_view toString(BackendPreference preference) noexcept {
    switch (preference) {
    case BackendPreference::Automatic:
        return "auto";
    case BackendPreference::X11:
        return "x11";
    case BackendPreference::Portal:
        return "portal";
    case BackendPreference::WaylandNative:
        return "wayland";
    case BackendPreference::XWayland:
        return "xwayland";
    }
    return "auto";
}

std::string_view toString(AudioServer server) noexcept {
    switch (server) {
    case AudioServer::Automatic:
        return "auto";
    case AudioServer::PulseAudio:
        return "pulseaudio";
    case AudioServer::PipeWire:
        return "pipewire";
    case AudioServer::Jack:
        return "jack";
    case AudioServer::Alsa:
        return "alsa";
    }
    return "auto";
}

std::string_view toString(Feature feature) noexcept {
    switch (feature) {
    case Feature::ImageDesktop:
        return "image-desktop";
    case Feature::ImageMonitor:
        return "image-monitor";
    case Feature::ImageRegion:
        return "image-region";
    case Feature::ImageWindow:
        return "image-window";
    case Feature::ImageActiveWindow:
        return "image-active-window";
    case Feature::VideoDesktop:
        return "video-desktop";
    case Feature::VideoMonitor:
        return "video-monitor";
    case Feature::VideoRegion:
        return "video-region";
    case Feature::VideoWindow:
        return "video-window";
    case Feature::VideoActiveWindow:
        return "video-active-window";
    case Feature::CursorToggle:
        return "cursor-toggle";
    case Feature::ClickHighlight:
        return "click-highlight";
    case Feature::WindowList:
        return "window-list";
    case Feature::SilentCapture:
        return "silent-capture";
    case Feature::Count:
        break;
    }
    return "unknown";
}

Feature imageFeature(TargetKind kind) noexcept {
    switch (kind) {
    case TargetKind::Desktop:
        return Feature::ImageDesktop;
    case TargetKind::Monitor:
        return Feature::ImageMonitor;
    case TargetKind::Region:
        return Feature::ImageRegion;
    case TargetKind::Window:
        return Feature::ImageWindow;
    case TargetKind::ActiveWindow:
        return Feature::ImageActiveWindow;
    }
    return Feature::ImageDesktop;
}

Feature videoFeature(TargetKind kind) noexcept {
    switch (kind) {
    case TargetKind::Desktop:
        return Feature::VideoDesktop;
    case TargetKind::Monitor:
        return Feature::VideoMonitor;
    case TargetKind::Region:
        return Feature::VideoRegion;
    case TargetKind::Window:
        return Feature::VideoWindow;
    case TargetKind::ActiveWindow:
        return Feature::VideoActiveWindow;
    }
    return Feature::VideoDesktop;
}

} // namespace lcs
