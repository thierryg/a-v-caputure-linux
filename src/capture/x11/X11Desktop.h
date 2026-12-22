// SPDX-License-Identifier: MIT
/// \file X11Desktop.h
/// \brief Monitor and window enumeration through RandR and EWMH.
#pragma once

#include "capture/interfaces/CaptureBackend.h"
#include "capture/x11/XcbConnection.h"

#include <mutex>

namespace lcs::x11 {

/// Location of a client inside the top-level window that the window manager created for it.
struct WindowPlacement {
    xcb_window_t topLevel =
        XCB_WINDOW_NONE; ///< Direct child of the root; the one Composite redirects.
    Rect frame;          ///< Top-level geometry in root coordinates.
    Rect visible;        ///< Area to capture inside the top-level, without client-side shadows.
    bool viewable = false;
};

/// \param decorations true to include the server-side frame.
[[nodiscard]] Result<WindowPlacement> locateWindow(const XcbConnection& x, xcb_window_t window,
                                                   bool decorations);

[[nodiscard]] Result<std::vector<MonitorInfo>> queryMonitors(const XcbConnection& x);

/// Thread-safe provider that owns a dedicated connection.
class X11Desktop final : public IMonitorProvider, public IWindowProvider {
public:
    explicit X11Desktop(std::unique_ptr<XcbConnection> connection) : x_(std::move(connection)) {}

    Result<std::vector<MonitorInfo>> monitors() override;
    Result<std::vector<WindowInfo>> windows() override;
    Result<WindowInfo> activeWindow() override;

    [[nodiscard]] Result<Rect> bounds();
    [[nodiscard]] const Extensions& extensions() const { return x_->extensions(); }

private:
    [[nodiscard]] Result<WindowInfo> describe(xcb_window_t window) const;

    std::mutex mutex_;
    std::unique_ptr<XcbConnection> x_;
};

} // namespace lcs::x11
