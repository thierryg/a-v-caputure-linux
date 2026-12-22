// SPDX-License-Identifier: MIT
/// \file Capture.h
/// \brief Value objects describing what to capture and what a backend can do.
#pragma once

#include "domain/Geometry.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace lcs {

enum class TargetKind {
    Desktop,     ///< Bounding box of all monitors.
    Monitor,     ///< One monitor, identified by connector name; empty = primary.
    Region,      ///< Rectangle in desktop coordinates.
    Window,      ///< One window. On Wayland the portal lets the user pick it.
    ActiveWindow ///< The window that has the input focus.
};

[[nodiscard]] std::string_view toString(TargetKind kind) noexcept;

struct CaptureTarget {
    TargetKind kind = TargetKind::Desktop;
    std::string monitor;
    Rect region;
    std::uint64_t window = 0;
};

struct MonitorInfo {
    std::string name;
    Rect geometry;
    bool primary = false;
};

struct WindowInfo {
    std::uint64_t id = 0;
    std::string title;
    std::string applicationClass;
    std::int64_t pid = 0;
    Rect geometry; ///< Including window manager decorations.
    bool minimized = false;
};

struct ImageCaptureRequest {
    CaptureTarget target;
    bool includeCursor = false;
    bool includeDecorations = true;
};

struct VideoCaptureRequest {
    CaptureTarget target;
    int framesPerSecond = 30;
    bool includeCursor = true;
    bool includeDecorations = true;
    bool highlightClicks = false;
};

/// Backend choice stored in the settings.
enum class BackendPreference {
    Automatic, ///< X11 on X11; portal, then native protocols, on Wayland.
    X11,
    Portal,        ///< XDG Desktop Portal and PipeWire.
    WaylandNative, ///< wlr-screencopy or ext-image-copy-capture.
    XWayland       ///< X11 clients of a Wayland session only.
};
[[nodiscard]] std::string_view toString(BackendPreference preference) noexcept;

/// User-visible abilities whose availability depends on the session.
enum class Feature {
    ImageDesktop,
    ImageMonitor,
    ImageRegion,
    ImageWindow,
    ImageActiveWindow,
    VideoDesktop,
    VideoMonitor,
    VideoRegion,
    VideoWindow,
    VideoActiveWindow,
    CursorToggle,
    ClickHighlight,
    WindowList,
    SilentCapture,
    Count
};
inline constexpr std::size_t kFeatureCount = static_cast<std::size_t>(Feature::Count);

[[nodiscard]] std::string_view toString(Feature feature) noexcept;

/// Why a feature is unavailable; translated by the presentation layer.
enum class Limitation {
    None,
    NotProbed,
    PortalMissing,        ///< The portal interface is absent.
    SourceTypeNotOffered, ///< The portal backend does not offer this source type.
    WaylandSecurityModel, ///< Wayland clients may not enumerate or select foreign windows.
    PipeWireNotBuilt,     ///< Built without libpipewire.
    ExtensionMissing      ///< The X server lacks a required extension.
};

struct Capability {
    bool supported = false;
    Limitation limitation = Limitation::NotProbed;
};

/// Feature → availability map produced by a backend at startup.
class CapabilityMatrix {
public:
    void allow(Feature f) { at(f) = {true, Limitation::None}; }
    void deny(Feature f, Limitation why) { at(f) = {false, why}; }
    /// By value: matrices are often temporaries.
    [[nodiscard]] Capability of(Feature f) const {
        return entries_.at(static_cast<std::size_t>(f));
    }
    [[nodiscard]] bool supports(Feature f) const { return of(f).supported; }

private:
    Capability& at(Feature f) { return entries_.at(static_cast<std::size_t>(f)); }
    std::array<Capability, kFeatureCount> entries_{};
};

/// Maps a target to the capability that guards it.
[[nodiscard]] Feature imageFeature(TargetKind kind) noexcept;
[[nodiscard]] Feature videoFeature(TargetKind kind) noexcept;

} // namespace lcs
