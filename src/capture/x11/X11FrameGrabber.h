// SPDX-License-Identifier: MIT
/// \file X11FrameGrabber.h
/// \brief Synchronous frame acquisition from the root window or a redirected window.
#pragma once

#include "capture/PacedVideoCapture.h"
#include "capture/x11/X11Desktop.h"

namespace lcs::x11 {

struct GrabOptions {
    bool cursor = false;
    bool decorations = true;
    bool highlightClicks = false;
};

/// Reusable grabber bound to one target. Confined to a single thread.
///
/// Transport: MIT-SHM when the server is local, core GetImage otherwise. The
/// returned view aliases the shared segment, so no copy is made here.
class X11FrameGrabber final : public IFrameGrabber {
public:
    [[nodiscard]] static Result<std::unique_ptr<X11FrameGrabber>>
    create(const std::string& display, const CaptureTarget& target, const GrabOptions& options);
    ~X11FrameGrabber() override;
    X11FrameGrabber(const X11FrameGrabber&) = delete;
    X11FrameGrabber& operator=(const X11FrameGrabber&) = delete;

    Result<std::optional<FrameView>> grab() override;

private:
    X11FrameGrabber(std::unique_ptr<XcbConnection> x, GrabOptions options)
        : x_(std::move(x)), options_(options) {}

    [[nodiscard]] Status bind(const CaptureTarget& target);
    /// Tracks moves and resizes and renews the off-screen pixmap when needed.
    [[nodiscard]] Status refreshWindow();
    [[nodiscard]] Status readPixels(xcb_drawable_t drawable, const Rect& area);
    [[nodiscard]] Status ensureSegment(std::size_t bytes);
    void releaseSegment() noexcept;
    void releasePixmap() noexcept;
    void drawPointer(const Canvas& canvas, Point origin);

    std::unique_ptr<XcbConnection> x_;
    GrabOptions options_;
    Rect area_;                             ///< Root-relative area for non-window targets.
    xcb_window_t window_ = XCB_WINDOW_NONE; ///< Client window for window targets.
    WindowPlacement placement_;
    xcb_pixmap_t pixmap_ = XCB_PIXMAP_NONE;

    xcb_shm_seg_t segment_ = 0;
    std::uint8_t* shared_ = nullptr;
    std::size_t sharedBytes_ = 0;
    MallocHandle<xcb_get_image_reply_t> fallback_;
    std::uint8_t* pixels_ = nullptr;
    PixelFormat format_ = PixelFormat::BGRx;
};

} // namespace lcs::x11
