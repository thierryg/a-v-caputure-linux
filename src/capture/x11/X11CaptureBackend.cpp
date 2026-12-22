// SPDX-License-Identifier: MIT
#include "capture/x11/X11CaptureBackend.h"

#include "capture/PacedVideoCapture.h"
#include "capture/x11/X11Desktop.h"
#include "capture/x11/X11FrameGrabber.h"
#include "core/Logger.h"

namespace lcs {
namespace {

using namespace x11;

/// Replaces ActiveWindow with a concrete window.
Result<CaptureTarget> resolve(const CaptureTarget& target, IWindowProvider& windows) {
    if (target.kind != TargetKind::ActiveWindow) {
        return target;
    }
    const auto active = windows.activeWindow();
    if (!active) {
        return active.error();
    }
    CaptureTarget resolved = target;
    resolved.kind = TargetKind::Window;
    resolved.window = active->id;
    return resolved;
}

class X11ImageCapture final : public IImageCapture {
public:
    X11ImageCapture(std::string display, IWindowProvider& windows)
        : display_(std::move(display)), windows_(windows) {}

    Result<Image> capture(const ImageCaptureRequest& request, std::stop_token) override {
        const auto target = resolve(request.target, windows_);
        if (!target) {
            return target.error();
        }
        auto grabber = X11FrameGrabber::create(
            display_, *target, {request.includeCursor, request.includeDecorations, false});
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

private:
    std::string display_;
    IWindowProvider& windows_;
};

class X11CaptureBackend final : public ICaptureBackend {
public:
    X11CaptureBackend(std::string name, std::string display,
                      std::unique_ptr<XcbConnection> connection)
        : name_(std::move(name)), display_(std::move(display)), desktop_(std::move(connection)) {}

    std::string name() const override { return name_; }

    CapabilityMatrix capabilities() const override {
        const Extensions& e = desktop_.extensions();
        CapabilityMatrix matrix;
        for (const auto f :
             {Feature::ImageDesktop, Feature::ImageMonitor, Feature::ImageRegion,
              Feature::VideoDesktop, Feature::VideoMonitor, Feature::VideoRegion,
              Feature::WindowList, Feature::SilentCapture, Feature::ClickHighlight}) {
            matrix.allow(f);
        }
        for (const auto f : {Feature::ImageWindow, Feature::ImageActiveWindow, Feature::VideoWindow,
                             Feature::VideoActiveWindow}) {
            e.composite ? matrix.allow(f) : matrix.deny(f, Limitation::ExtensionMissing);
        }
        e.xfixes ? matrix.allow(Feature::CursorToggle)
                 : matrix.deny(Feature::CursorToggle, Limitation::ExtensionMissing);
        return matrix;
    }

    std::unique_ptr<IImageCapture> createImageCapture() override {
        return std::make_unique<X11ImageCapture>(display_, desktop_);
    }
    std::unique_ptr<IVideoCapture> createVideoCapture() override {
        return std::make_unique<PacedVideoCapture>(
            [this](const VideoCaptureRequest& request) -> Result<std::unique_ptr<IFrameGrabber>> {
                const auto target = resolve(request.target, desktop_);
                if (!target) {
                    return target.error();
                }
                auto grabber = X11FrameGrabber::create(
                    display_, *target,
                    {request.includeCursor, request.includeDecorations, request.highlightClicks});
                if (!grabber) {
                    return grabber.error();
                }
                return std::unique_ptr<IFrameGrabber>(std::move(*grabber));
            });
    }
    IMonitorProvider& monitorProvider() override { return desktop_; }
    IWindowProvider* windowProvider() override { return &desktop_; }
    Result<Rect> desktopBounds() override { return desktop_.bounds(); }

private:
    std::string name_;
    std::string display_;
    X11Desktop desktop_;
};

} // namespace

Result<std::unique_ptr<ICaptureBackend>> createX11CaptureBackend(const std::string& display,
                                                                 const std::string& name) {
    auto connection = XcbConnection::open(display);
    if (!connection) {
        return connection.error();
    }
    const Extensions& e = (*connection)->extensions();
    logInfo("capture.x11", "X11 backend ready",
            {{"shm", e.shm ? "yes" : "no"},
             {"randr", e.randr ? "yes" : "no"},
             {"composite", e.composite ? "yes" : "no"},
             {"xfixes", e.xfixes ? "yes" : "no"}});
    return std::unique_ptr<ICaptureBackend>(
        std::make_unique<X11CaptureBackend>(name, display, std::move(connection).value()));
}

} // namespace lcs
