// SPDX-License-Identifier: MIT
#include "capture/portal/PortalCaptureBackend.h"

#include "capture/portal/ScreenCastSession.h"
#include "core/Logger.h"
#ifdef LCS_HAVE_PIPEWIRE
#include "capture/pipewire/PipeWireVideoStream.h"
#endif

#include <QFile>
#include <QImage>
#include <QUrl>
#include <algorithm>
#include <atomic>
#include <condition_variable>

namespace lcs {
namespace {

using namespace portal;

class SnapshotMonitorProvider final : public IMonitorProvider {
public:
    explicit SnapshotMonitorProvider(std::vector<MonitorInfo> monitors)
        : monitors_(std::move(monitors)) {}
    Result<std::vector<MonitorInfo>> monitors() override { return monitors_; }

    /// Bounding box of the logical desktop.
    [[nodiscard]] Rect bounds() const {
        Rect all;
        for (const auto& m : monitors_) {
            all = all.united(m.geometry);
        }
        return all;
    }
    [[nodiscard]] const MonitorInfo* find(const std::string& name) const {
        const auto it = std::find_if(monitors_.begin(), monitors_.end(), [&](const auto& m) {
            return name.empty() ? m.primary : m.name == name;
        });
        return it == monitors_.end() ? nullptr : &*it;
    }

private:
    std::vector<MonitorInfo> monitors_;
};

/// Maps a logical rectangle to pixels of an image that shows \p logicalBounds.
Rect toPixels(const Rect& logical, const Rect& logicalBounds, Size pixels) {
    return mapRect(logical, logicalBounds, {0, 0, pixels.width, pixels.height});
}

#ifdef LCS_HAVE_PIPEWIRE
/// Portal session plus PipeWire stream: the Wayland implementation of continuous capture.
class PortalVideoCapture final : public IVideoCapture {
public:
    explicit PortalVideoCapture(FirstFrame policy) : policy_(policy) {}
    ~PortalVideoCapture() override { PortalVideoCapture::stop(); }

    Result<VideoStreamInfo> start(const VideoCaptureRequest& request, IFrameSink& sink,
                                  std::stop_token stopToken) override {
        stop();
        const bool window = request.target.kind == TargetKind::Window ||
                            request.target.kind == TargetKind::ActiveWindow;
        session_ = makeScreenCastSession(client_);
        const auto stream = session_->open(window ? kSourceWindow : kSourceMonitor,
                                           request.includeCursor, stopToken);
        if (!stream) {
            return stream.error();
        }
        IFrameSink* target = &sink;
        if (request.target.kind == TargetKind::Region) {
            target = nullptr;
            if (!stream->size) {
                return Error(ErrorCode::UnsupportedFeature,
                             "the portal does not report the stream geometry");
            }
            const Point origin = stream->position.value_or(Point{});
            const Rect monitor{origin.x, origin.y, stream->size->width, stream->size->height};
            if (request.target.region.intersected(monitor).empty()) {
                return Error(ErrorCode::SourceUnavailable,
                             "the selected region is not on the monitor that was shared");
            }
            region_ = std::make_unique<RegionSink>(sink, request.target.region, monitor);
            target = region_.get();
        }
        auto remote = session_->openPipeWireRemote();
        if (!remote) {
            return remote.error();
        }
        ended_ = std::make_unique<EndOnce>(*target);
        session_->setClosedHandler([ended = ended_.get()] {
            ended->onStreamEnded(Error(ErrorCode::SourceLost, "screen sharing was stopped"));
        });
        auto info = stream_.start(std::move(remote).value(), stream->nodeId,
                                  request.framesPerSecond, *ended_, policy_, stopToken);
        if (info && region_) {
            info->size = region_->croppedSize(info->size);
        }
        return info;
    }

    void stop() override {
        session_.reset(); // Closes the session; its handler can no longer run.
        stream_.stop();
        ended_.reset();
        region_.reset();
    }

private:
    /// Crops frames; the pixel area is derived from the first frame because the
    /// ratio between logical and physical size is unknown before.
    class RegionSink final : public IFrameSink {
    public:
        RegionSink(IFrameSink& next, Rect region, Rect monitor)
            : next_(next), region_(region), monitor_(monitor) {}
        void onFrame(const FrameView& frame) override {
            const Rect area = toPixels(region_, monitor_, frame.size);
            if (!area.empty()) {
                next_.onFrame(frame.cropped(area));
            }
        }
        void onStreamEnded(const Error& reason) override { next_.onStreamEnded(reason); }
        [[nodiscard]] Size croppedSize(Size frame) const {
            return toPixels(region_, monitor_, frame).size();
        }

    private:
        IFrameSink& next_;
        Rect region_;
        Rect monitor_;
    };

    /// The end can be reported by D-Bus and by PipeWire; forward only the first report.
    class EndOnce final : public IFrameSink {
    public:
        explicit EndOnce(IFrameSink& next) : next_(next) {}
        void onFrame(const FrameView& frame) override {
            if (!ended_.load()) {
                next_.onFrame(frame);
            }
        }
        void onStreamEnded(const Error& reason) override {
            if (!ended_.exchange(true)) {
                next_.onStreamEnded(reason);
            }
        }

    private:
        IFrameSink& next_;
        std::atomic<bool> ended_{false};
    };

    FirstFrame policy_;
    PortalClient client_;
    ScreenCastSessionPtr session_;
    std::unique_ptr<RegionSink> region_;
    std::unique_ptr<EndOnce> ended_;
    PipeWireVideoStream stream_;
};

/// Keeps the first frame of a stream.
class FirstFrameSink final : public IFrameSink {
public:
    void onFrame(const FrameView& frame) override {
        const std::lock_guard lock(mutex_);
        if (image_.empty()) {
            image_ = Image::fromView(frame);
        }
    }
    void onStreamEnded(const Error&) override {}
    Image take() {
        const std::lock_guard lock(mutex_);
        return std::move(image_);
    }

private:
    std::mutex mutex_;
    Image image_;
};
#endif

class PortalImageCapture final : public IImageCapture {
public:
    explicit PortalImageCapture(const SnapshotMonitorProvider& monitors) : monitors_(monitors) {}

    Result<Image> capture(const ImageCaptureRequest& request, std::stop_token stop) override {
        if (request.target.kind == TargetKind::Window ||
            request.target.kind == TargetKind::ActiveWindow) {
            return captureWindow(request, stop);
        }
        auto desktop = captureDesktop(stop);
        if (!desktop || request.target.kind == TargetKind::Desktop) {
            return desktop;
        }
        Rect logical = request.target.region;
        if (request.target.kind == TargetKind::Monitor) {
            const auto* monitor = monitors_.find(request.target.monitor);
            if (!monitor) {
                return Error(ErrorCode::SourceUnavailable,
                             "monitor '" + request.target.monitor + "' is not connected");
            }
            logical = monitor->geometry;
        }
        return desktop->cropped(toPixels(logical, monitors_.bounds(), desktop->size()));
    }

private:
    Result<Image> captureDesktop(const std::stop_token& stop) {
        const auto result =
            client_.request(QLatin1String(kScreenshot), QStringLiteral("Screenshot"), {QString()},
                            {{QStringLiteral("interactive"), false}}, stop, kInteractiveTimeout);
        if (!result) {
            return result.error();
        }
        const QUrl url(result->value(QStringLiteral("uri")).toString());
        if (!url.isLocalFile()) {
            return Error(ErrorCode::PortalUnavailable, "the portal returned no local file");
        }
        QImage picture(url.toLocalFile());
        if (picture.isNull()) {
            return Error(ErrorCode::SourceUnavailable, "the portal screenshot cannot be decoded");
        }
        // The portal creates this file on our behalf; do not leave a stray copy behind.
        if (!QFile::remove(url.toLocalFile())) {
            logWarning("capture.portal", "cannot remove the temporary portal screenshot");
        }
        picture.convertTo(QImage::Format_RGBA8888);
        return Image::fromView({picture.constBits(),
                                {picture.width(), picture.height()},
                                static_cast<std::size_t>(picture.bytesPerLine()),
                                PixelFormat::RGBA,
                                Clock::now()});
    }

    /// The Screenshot portal cannot target a window, so take one ScreenCast frame.
    Result<Image> captureWindow(const ImageCaptureRequest& request, const std::stop_token& stop) {
#ifdef LCS_HAVE_PIPEWIRE
        PortalVideoCapture cast(FirstFrame::Required);
        FirstFrameSink sink;
        VideoCaptureRequest video;
        video.target = request.target;
        video.includeCursor = request.includeCursor;
        const auto info = cast.start(video, sink, stop);
        cast.stop();
        if (!info) {
            return info.error();
        }
        Image image = sink.take();
        if (image.empty()) {
            return Error(ErrorCode::SourceUnavailable, "the window delivered no content");
        }
        image.unpremultiply();
        return image;
#else
        (void)request;
        (void)stop;
        return Error(ErrorCode::PipeWireUnavailable, "PipeWire support is not compiled in");
#endif
    }

    PortalClient client_;
    const SnapshotMonitorProvider& monitors_;
};

/// Used when PipeWire support is compiled out.
class UnavailableVideoCapture final : public IVideoCapture {
public:
    Result<VideoStreamInfo> start(const VideoCaptureRequest&, IFrameSink&,
                                  std::stop_token) override {
        return Error(ErrorCode::PipeWireUnavailable, "PipeWire support is not compiled in");
    }
    void stop() override {}
};

class PortalCaptureBackend final : public ICaptureBackend {
public:
    PortalCaptureBackend(std::vector<MonitorInfo> monitors, uint screenshotVersion,
                         uint screenCastVersion, uint sourceTypes, uint cursorModes)
        : monitors_(std::move(monitors)) {
        const auto setImage = [&](Feature f) {
            screenshotVersion > 0 ? matrix_.allow(f) : matrix_.deny(f, Limitation::PortalMissing);
        };
        setImage(Feature::ImageDesktop);
        setImage(Feature::ImageMonitor);
        setImage(Feature::ImageRegion);

        const auto setCast = [&](Feature f, uint sourceType) {
#ifdef LCS_HAVE_PIPEWIRE
            if (screenCastVersion == 0) {
                matrix_.deny(f, Limitation::PortalMissing);
            } else if ((sourceTypes & sourceType) == 0) {
                matrix_.deny(f, Limitation::SourceTypeNotOffered);
            } else {
                matrix_.allow(f);
            }
#else
            (void)screenCastVersion, (void)sourceTypes, (void)sourceType;
            matrix_.deny(f, Limitation::PipeWireNotBuilt);
#endif
        };
        setCast(Feature::VideoMonitor, kSourceMonitor);
        setCast(Feature::VideoRegion, kSourceMonitor);
        setCast(Feature::VideoWindow, kSourceWindow);
        setCast(Feature::ImageWindow, kSourceWindow);
        matrix_.deny(Feature::VideoDesktop, Limitation::SourceTypeNotOffered);
        for (const auto f :
             {Feature::ImageActiveWindow, Feature::VideoActiveWindow, Feature::WindowList,
              Feature::SilentCapture, Feature::ClickHighlight}) {
            matrix_.deny(f, Limitation::WaylandSecurityModel);
        }
        (cursorModes & kCursorHidden) != 0 && (cursorModes & kCursorEmbedded) != 0
            ? matrix_.allow(Feature::CursorToggle)
            : matrix_.deny(Feature::CursorToggle, Limitation::SourceTypeNotOffered);
    }

    std::string name() const override {
        return "XDG Desktop Portal";
    }
    CapabilityMatrix capabilities() const override {
        return matrix_;
    }
    std::unique_ptr<IImageCapture> createImageCapture() override {
        return std::make_unique<PortalImageCapture>(monitors_);
    }
    std::unique_ptr<IVideoCapture> createVideoCapture() override {
#ifdef LCS_HAVE_PIPEWIRE
        return std::make_unique<PortalVideoCapture>(FirstFrame::BlackIfStatic);
#else
        return std::make_unique<UnavailableVideoCapture>();
#endif
    }
    IMonitorProvider& monitorProvider() override {
        return monitors_;
    }
    IWindowProvider* windowProvider() override {
        return nullptr;
    }
    Result<Rect> desktopBounds() override {
        return monitors_.bounds();
    }

private:
    SnapshotMonitorProvider monitors_;
    CapabilityMatrix matrix_;
};

} // namespace

Result<std::unique_ptr<ICaptureBackend>>
createPortalCaptureBackend(std::vector<MonitorInfo> monitors) {
    const PortalClient client;
    const uint screenshot = client.version(QLatin1String(kScreenshot));
    const uint screenCast = client.version(QLatin1String(kScreenCast));
    if (screenshot == 0 && screenCast == 0) {
        return Error(ErrorCode::PortalUnavailable,
                     "XDG Desktop Portal offers neither Screenshot nor ScreenCast");
    }
    const uint types =
        client.property(QLatin1String(kScreenCast), QStringLiteral("AvailableSourceTypes"))
            .toUInt();
    const uint cursors =
        client.property(QLatin1String(kScreenCast), QStringLiteral("AvailableCursorModes"))
            .toUInt();
    logInfo("capture.portal", "portal backend ready",
            {{"screenshot", std::to_string(screenshot)},
             {"screencast", std::to_string(screenCast)},
             {"sourceTypes", std::to_string(types)}});
    return std::unique_ptr<ICaptureBackend>(std::make_unique<PortalCaptureBackend>(
        std::move(monitors), screenshot, screenCast, types, cursors));
}

} // namespace lcs
