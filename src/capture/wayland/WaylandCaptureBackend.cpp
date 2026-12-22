// SPDX-License-Identifier: MIT
#include "capture/wayland/WaylandCaptureBackend.h"

#include "capture/wayland/WaylandGrabbers.h"
#include "core/Logger.h"

namespace lcs {
namespace {

using namespace wayland;

Result<std::unique_ptr<IFrameGrabber>> createGrabber(const CaptureTarget& target, bool cursor) {
    if (target.kind == TargetKind::ActiveWindow) {
        return Error(ErrorCode::UnsupportedFeature,
                     "Wayland does not reveal which window is active");
    }
    return target.kind == TargetKind::Window ? ToplevelGrabber::create(target.window, cursor)
                                             : DesktopGrabber::create(target, cursor);
}

class WaylandImageCapture final : public IImageCapture {
public:
    Result<Image> capture(const ImageCaptureRequest& request, std::stop_token) override {
        auto grabber = createGrabber(request.target, request.includeCursor);
        if (!grabber) {
            return grabber.error();
        }
        const auto frame = (*grabber)->grab();
        if (!frame) {
            return frame.error();
        }
        Image image = Image::fromView(**frame);
        image.unpremultiply();
        return image;
    }
};

/// Opens a short-lived connection per query, so results are always current.
class WaylandDesktop final : public IMonitorProvider, public IWindowProvider {
public:
    Result<std::vector<MonitorInfo>> monitors() override {
        const auto connection = WaylandConnection::open();
        if (!connection) {
            return connection.error();
        }
        return (*connection)->monitors();
    }
    Result<std::vector<WindowInfo>> windows() override {
        const auto connection = WaylandConnection::open();
        if (!connection) {
            return connection.error();
        }
        std::vector<WindowInfo> windows;
        for (const auto& toplevel : (*connection)->toplevels()) {
            if (!toplevel->closed) {
                // The protocol does not disclose geometry or process identifiers.
                windows.push_back(
                    {windowId(*toplevel), toplevel->title, toplevel->applicationId, 0, {}, false});
            }
        }
        return windows;
    }
    Result<WindowInfo> activeWindow() override {
        return Error(ErrorCode::UnsupportedFeature,
                     "Wayland does not reveal which window is active");
    }
};

class WaylandCaptureBackend final : public ICaptureBackend {
public:
    WaylandCaptureBackend(std::string protocol, bool outputs, bool toplevels)
        : protocol_(std::move(protocol)), toplevels_(toplevels) {
        for (const auto f : {Feature::ImageDesktop, Feature::ImageMonitor, Feature::ImageRegion,
                             Feature::VideoDesktop, Feature::VideoMonitor, Feature::VideoRegion,
                             Feature::CursorToggle, Feature::SilentCapture}) {
            outputs ? matrix_.allow(f) : matrix_.deny(f, Limitation::SourceTypeNotOffered);
        }
        for (const auto f : {Feature::ImageWindow, Feature::VideoWindow, Feature::WindowList}) {
            toplevels ? matrix_.allow(f) : matrix_.deny(f, Limitation::SourceTypeNotOffered);
        }
        for (const auto f :
             {Feature::ImageActiveWindow, Feature::VideoActiveWindow, Feature::ClickHighlight}) {
            matrix_.deny(f, Limitation::WaylandSecurityModel);
        }
    }

    std::string name() const override { return "Wayland (" + protocol_ + ")"; }
    CapabilityMatrix capabilities() const override { return matrix_; }
    std::unique_ptr<IImageCapture> createImageCapture() override {
        return std::make_unique<WaylandImageCapture>();
    }
    std::unique_ptr<IVideoCapture> createVideoCapture() override {
        return std::make_unique<PacedVideoCapture>([](const VideoCaptureRequest& request) {
            return createGrabber(request.target, request.includeCursor);
        });
    }
    IMonitorProvider& monitorProvider() override { return desktop_; }
    IWindowProvider* windowProvider() override { return toplevels_ ? &desktop_ : nullptr; }
    Result<Rect> desktopBounds() override {
        const auto monitors = desktop_.monitors();
        if (!monitors) {
            return monitors.error();
        }
        Rect bounds;
        for (const auto& monitor : *monitors) {
            bounds = bounds.united(monitor.geometry);
        }
        return bounds;
    }

private:
    std::string protocol_;
    bool toplevels_;
    CapabilityMatrix matrix_;
    WaylandDesktop desktop_;
};

} // namespace

Result<std::unique_ptr<ICaptureBackend>> createWaylandCaptureBackend() {
    const auto connection = WaylandConnection::open();
    if (!connection) {
        return connection.error();
    }
    const WaylandConnection& c = **connection;
    const bool outputs = c.hasExtOutputs() || c.screencopy() != nullptr;
    if (!c.shm() || (!outputs && !c.hasExtToplevels())) {
        return Error(ErrorCode::UnsupportedDisplay,
                     "the compositor offers no screen capture protocol");
    }
    const std::string protocol =
        c.hasExtOutputs() ? "ext-image-copy-capture-v1" : "wlr-screencopy-unstable-v1";
    logInfo("capture.wayland", "native Wayland backend ready",
            {{"protocol", protocol}, {"windows", c.hasExtToplevels() ? "yes" : "no"}});
    return std::unique_ptr<ICaptureBackend>(
        std::make_unique<WaylandCaptureBackend>(protocol, outputs, c.hasExtToplevels()));
}

} // namespace lcs
