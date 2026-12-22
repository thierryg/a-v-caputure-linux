// SPDX-License-Identifier: MIT
/// \file CaptureBackend.h
/// \brief Contracts between the application layer and the capture backends.
///
/// No type of this header depends on X11, Wayland, PipeWire, Qt, or FFmpeg.
/// Region capture has no dedicated interface: a region is a CaptureTarget that
/// each backend implements in the cheapest way it can (server-side sub-image on
/// X11, client-side crop on Wayland).
#pragma once

#include "core/Result.h"
#include "domain/Capture.h"
#include "domain/Image.h"

#include <memory>
#include <stop_token>
#include <string>
#include <vector>

namespace lcs {

/// Enumerates monitors in the coordinate space expected by CaptureTarget::region.
class IMonitorProvider {
public:
    virtual ~IMonitorProvider() = default;
    [[nodiscard]] virtual Result<std::vector<MonitorInfo>> monitors() = 0;
};

/// Enumerates windows. Available only where the display server permits it.
class IWindowProvider {
public:
    virtual ~IWindowProvider() = default;
    /// Top-level application windows, topmost first.
    [[nodiscard]] virtual Result<std::vector<WindowInfo>> windows() = 0;
    [[nodiscard]] virtual Result<WindowInfo> activeWindow() = 0;
};

/// Captures exactly one frame.
class IImageCapture {
public:
    virtual ~IImageCapture() = default;
    /// Blocks, possibly for as long as a permission dialog is open; call it on a
    /// worker thread. \p stop aborts the wait with ErrorCode::Cancelled.
    [[nodiscard]] virtual Result<Image> capture(const ImageCaptureRequest& request,
                                                std::stop_token stop) = 0;
};

/// Observer of a video stream. Callbacks run on a backend-owned thread.
class IFrameSink {
public:
    virtual ~IFrameSink() = default;
    /// \p frame is valid only during the call. Must return quickly.
    virtual void onFrame(const FrameView& frame) = 0;
    /// Called at most once when the source ends by itself; no frames follow.
    virtual void onStreamEnded(const Error& reason) = 0;
};

struct VideoStreamInfo {
    Size size; ///< Size of the first frame; later frames may differ if a window is resized.
};

/// Continuous capture of one source.
class IVideoCapture {
public:
    virtual ~IVideoCapture() = default;
    /// Blocks until the first frame geometry is known. \p sink must outlive the capture.
    [[nodiscard]] virtual Result<VideoStreamInfo> start(const VideoCaptureRequest& request,
                                                        IFrameSink& sink, std::stop_token stop) = 0;
    /// Idempotent. When it returns, no callback is running and none will follow.
    virtual void stop() = 0;
};

/// Abstract Factory: a family of capture objects for one display technology.
class ICaptureBackend {
public:
    virtual ~ICaptureBackend() = default;
    [[nodiscard]] virtual std::string name() const = 0;
    [[nodiscard]] virtual CapabilityMatrix capabilities() const = 0;
    [[nodiscard]] virtual std::unique_ptr<IImageCapture> createImageCapture() = 0;
    [[nodiscard]] virtual std::unique_ptr<IVideoCapture> createVideoCapture() = 0;
    [[nodiscard]] virtual IMonitorProvider& monitorProvider() = 0;
    /// \return nullptr when the display server forbids window enumeration.
    [[nodiscard]] virtual IWindowProvider* windowProvider() = 0;
    /// Area shown by a TargetKind::Desktop image, in CaptureTarget::region coordinates.
    [[nodiscard]] virtual Result<Rect> desktopBounds() = 0;
};

/// Decorator that forwards only a sub-rectangle of each frame.
class CroppingSink final : public IFrameSink {
public:
    CroppingSink(IFrameSink& next, Rect area) : next_(next), area_(area) {}
    void onFrame(const FrameView& frame) override {
        const Rect visible = area_.intersected({0, 0, frame.size.width, frame.size.height});
        if (!visible.empty()) {
            next_.onFrame(frame.cropped(visible));
        }
    }
    void onStreamEnded(const Error& reason) override { next_.onStreamEnded(reason); }

private:
    IFrameSink& next_;
    Rect area_;
};

} // namespace lcs
