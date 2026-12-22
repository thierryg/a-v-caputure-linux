// SPDX-License-Identifier: MIT
#include "capture/wayland/WaylandGrabbers.h"

#include <algorithm>
#include <cmath>
#include <functional>

namespace lcs::wayland {
namespace {

using namespace std::chrono_literals;

constexpr auto kFrameTimeout = 5s;
/// ext-image-copy-capture answers only when the content changes.
constexpr auto kDamageWait = 5ms;

Error timeout() {
    return {ErrorCode::Timeout, "the compositor delivered no frame"};
}

class ScreencopyCapture final : public ISourceCapture {
public:
    ScreencopyCapture(WaylandConnection& connection, const Output& output, bool cursor)
        : connection_(connection), output_(output), cursor_(cursor) {}

    Result<bool> update() override {
        announced_ = {};
        outcome_ = Outcome::Pending;
        inverted_ = false;
        const Proxy<zwlr_screencopy_frame_v1> frame(zwlr_screencopy_manager_v1_capture_output(
            connection_.screencopy(), cursor_ ? 1 : 0, output_.handle.get()));
        zwlr_screencopy_frame_v1_add_listener(frame.get(), &kListener, this);
        const auto described = connection_.dispatchUntil(
            [this] { return !announced_.size.empty() || outcome_ == Outcome::Failed; },
            kFrameTimeout);
        if (!described || !*described || outcome_ == Outcome::Failed) {
            return failure(described);
        }
        if (!buffer_ || !(announced_ == allocated_)) {
            auto created = ShmBuffer::create(connection_.shm(), announced_.size, announced_.stride,
                                             announced_.format);
            if (!created) {
                return created.error();
            }
            buffer_ = std::move(*created);
            allocated_ = announced_;
        }
        zwlr_screencopy_frame_v1_copy(frame.get(), buffer_->handle());
        const auto finished = connection_.dispatchUntil(
            [this] { return outcome_ != Outcome::Pending; }, kFrameTimeout);
        if (!finished || !*finished || outcome_ == Outcome::Failed) {
            return failure(finished);
        }
        return true;
    }
    FrameView view() const override { return buffer_->view(); }
    Transform transform() const override {
        return inverted_ && output_.transform == Transform::Normal ? Transform::Flipped180
                                                                   : output_.transform;
    }

private:
    enum class Outcome { Pending, Ready, Failed };
    struct Description {
        Size size;
        int stride = 0;
        std::uint32_t format = 0;
        bool operator==(const Description&) const = default;
    };

    static Error failure(const Result<bool>& dispatched) {
        if (!dispatched) {
            return dispatched.error();
        }
        return *dispatched
                   ? Error(ErrorCode::SourceLost, "the compositor refused to copy the output")
                   : timeout();
    }

    static const zwlr_screencopy_frame_v1_listener kListener;

    WaylandConnection& connection_;
    const Output& output_;
    bool cursor_;
    Description announced_;
    Description allocated_;
    Outcome outcome_ = Outcome::Pending;
    bool inverted_ = false;
    std::unique_ptr<ShmBuffer> buffer_;
};

const zwlr_screencopy_frame_v1_listener ScreencopyCapture::kListener{
    .buffer =
        [](void* data, zwlr_screencopy_frame_v1*, std::uint32_t format, std::uint32_t width,
           std::uint32_t height, std::uint32_t stride) {
            static_cast<ScreencopyCapture*>(data)->announced_ = {
                {static_cast<int>(width), static_cast<int>(height)},
                static_cast<int>(stride),
                format};
        },
    .flags =
        [](void* data, zwlr_screencopy_frame_v1*, std::uint32_t flags) {
            static_cast<ScreencopyCapture*>(data)->inverted_ =
                (flags & ZWLR_SCREENCOPY_FRAME_V1_FLAGS_Y_INVERT) != 0;
        },
    .ready =
        [](void* data, zwlr_screencopy_frame_v1*, std::uint32_t, std::uint32_t, std::uint32_t) {
            static_cast<ScreencopyCapture*>(data)->outcome_ = Outcome::Ready;
        },
    .failed =
        [](void* data, zwlr_screencopy_frame_v1*) {
            static_cast<ScreencopyCapture*>(data)->outcome_ = Outcome::Failed;
        },
    .damage = [](void*, zwlr_screencopy_frame_v1*, std::uint32_t, std::uint32_t, std::uint32_t,
                 std::uint32_t) {},
    .linux_dmabuf = [](void*, zwlr_screencopy_frame_v1*, std::uint32_t, std::uint32_t,
                       std::uint32_t) {},
    .buffer_done = [](void*, zwlr_screencopy_frame_v1*) {},
};

/// One long-lived session; frames complete when the source is damaged.
class ExtCopyCapture final : public ISourceCapture {
public:
    ExtCopyCapture(WaylandConnection& connection, ext_image_capture_source_v1* source, bool cursor)
        : connection_(connection), source_(source),
          session_(ext_image_copy_capture_manager_v1_create_session(
              connection.copyCapture(), source,
              cursor ? EXT_IMAGE_COPY_CAPTURE_MANAGER_V1_OPTIONS_PAINT_CURSORS : 0)) {
        ext_image_copy_capture_session_v1_add_listener(session_.get(), &kSessionListener, this);
    }

    Result<bool> update() override {
        if (!frame_) {
            if (const Status status = request(); !status) {
                return status.error();
            }
        }
        // Until the first frame exists, waiting for it is mandatory.
        const auto done = connection_.dispatchUntil(
            [this] { return stopped_ || outcome_ != Outcome::Pending; },
            current_ ? kDamageWait : std::chrono::milliseconds(kFrameTimeout));
        if (!done) {
            return done.error();
        }
        if (stopped_) {
            return Error(ErrorCode::SourceLost, "the capture source was closed");
        }
        if (!*done) {
            return current_ ? Result<bool>(false) : Result<bool>(timeout());
        }
        frame_.reset();
        if (outcome_ == Outcome::Failed) {
            if (reason_ == EXT_IMAGE_COPY_CAPTURE_FRAME_V1_FAILURE_REASON_BUFFER_CONSTRAINTS &&
                ++retries_ <= kMaxRetries) {
                next_.reset(); // The source was resized; new constraints have been announced.
                return current_ ? Result<bool>(false) : update();
            }
            return Error(ErrorCode::SourceLost, "the compositor failed to copy the source");
        }
        retries_ = 0;
        std::swap(current_, next_);
        transform_ = pendingTransform_;
        return true;
    }
    FrameView view() const override { return current_->view(); }
    Transform transform() const override { return transform_; }

private:
    enum class Outcome { Pending, Ready, Failed };
    static constexpr int kMaxRetries = 10;

    Status request() {
        const auto ready = connection_.dispatchUntil(
            [this] { return stopped_ || constraintsDone_; }, kFrameTimeout);
        if (!ready) {
            return ready.error();
        }
        if (stopped_ || !*ready) {
            return stopped_ ? Error(ErrorCode::SourceLost, "the capture source was closed")
                            : timeout();
        }
        if (format_ == kNoFormat) {
            return Error(ErrorCode::UnsupportedFeature,
                         "the compositor offers no 8-bit shared memory format");
        }
        if (!next_ || next_->view().size != size_) {
            auto created =
                ShmBuffer::create(connection_.shm(), size_, size_.width * kBytesPerPixel, format_);
            if (!created) {
                return created.error();
            }
            next_ = std::move(*created);
        }
        outcome_ = Outcome::Pending;
        frame_.reset(ext_image_copy_capture_session_v1_create_frame(session_.get()));
        ext_image_copy_capture_frame_v1_add_listener(frame_.get(), &kFrameListener, this);
        ext_image_copy_capture_frame_v1_attach_buffer(frame_.get(), next_->handle());
        // Buffers alternate, so each one is stale; request a complete copy.
        ext_image_copy_capture_frame_v1_damage_buffer(frame_.get(), 0, 0, size_.width,
                                                      size_.height);
        ext_image_copy_capture_frame_v1_capture(frame_.get());
        return {};
    }

    static constexpr std::uint32_t kNoFormat = UINT32_MAX;
    static const ext_image_copy_capture_session_v1_listener kSessionListener;
    static const ext_image_copy_capture_frame_v1_listener kFrameListener;

    WaylandConnection& connection_;
    Proxy<ext_image_capture_source_v1> source_;
    Proxy<ext_image_copy_capture_session_v1> session_;
    Proxy<ext_image_copy_capture_frame_v1> frame_;
    std::unique_ptr<ShmBuffer> current_;
    std::unique_ptr<ShmBuffer> next_;
    Size size_;
    std::uint32_t format_ = kNoFormat;
    bool constraintsDone_ = false;
    bool stopped_ = false;
    int retries_ = 0;
    std::uint32_t reason_ = 0;
    Outcome outcome_ = Outcome::Pending;
    Transform transform_ = Transform::Normal;
    Transform pendingTransform_ = Transform::Normal;
};

const ext_image_copy_capture_session_v1_listener ExtCopyCapture::kSessionListener{
    .buffer_size =
        [](void* data, ext_image_copy_capture_session_v1*, std::uint32_t width,
           std::uint32_t height) {
            auto& self = *static_cast<ExtCopyCapture*>(data);
            self.size_ = {static_cast<int>(width), static_cast<int>(height)};
            self.format_ = kNoFormat; // A new batch of constraints starts.
            self.constraintsDone_ = false;
        },
    .shm_format =
        [](void* data, ext_image_copy_capture_session_v1*, std::uint32_t format) {
            auto& self = *static_cast<ExtCopyCapture*>(data);
            if (self.format_ == kNoFormat && fromShmFormat(format)) {
                self.format_ = format;
            }
        },
    .dmabuf_device = [](void*, ext_image_copy_capture_session_v1*, wl_array*) {},
    .dmabuf_format = [](void*, ext_image_copy_capture_session_v1*, std::uint32_t, wl_array*) {},
    .done =
        [](void* data, ext_image_copy_capture_session_v1*) {
            static_cast<ExtCopyCapture*>(data)->constraintsDone_ = true;
        },
    .stopped =
        [](void* data, ext_image_copy_capture_session_v1*) {
            static_cast<ExtCopyCapture*>(data)->stopped_ = true;
        },
};

const ext_image_copy_capture_frame_v1_listener ExtCopyCapture::kFrameListener{
    .transform =
        [](void* data, ext_image_copy_capture_frame_v1*, std::uint32_t transform) {
            static_cast<ExtCopyCapture*>(data)->pendingTransform_ =
                static_cast<Transform>(transform);
        },
    .damage = [](void*, ext_image_copy_capture_frame_v1*, std::int32_t, std::int32_t, std::int32_t,
                 std::int32_t) {},
    .presentation_time = [](void*, ext_image_copy_capture_frame_v1*, std::uint32_t, std::uint32_t,
                            std::uint32_t) {},
    .ready =
        [](void* data, ext_image_copy_capture_frame_v1*) {
            static_cast<ExtCopyCapture*>(data)->outcome_ = Outcome::Ready;
        },
    .failed =
        [](void* data, ext_image_copy_capture_frame_v1*, std::uint32_t reason) {
            auto& self = *static_cast<ExtCopyCapture*>(data);
            self.reason_ = reason;
            self.outcome_ = Outcome::Failed;
        },
};

} // namespace

std::unique_ptr<ISourceCapture> captureWithScreencopy(WaylandConnection& connection,
                                                      const Output& output, bool cursor) {
    return std::make_unique<ScreencopyCapture>(connection, output, cursor);
}
std::unique_ptr<ISourceCapture> captureWithExt(WaylandConnection& connection, const Output& output,
                                               bool cursor) {
    return std::make_unique<ExtCopyCapture>(
        connection,
        ext_output_image_capture_source_manager_v1_create_source(connection.outputSources(),
                                                                 output.handle.get()),
        cursor);
}
std::unique_ptr<ISourceCapture> captureWithExt(WaylandConnection& connection,
                                               const Toplevel& toplevel, bool cursor) {
    return std::make_unique<ExtCopyCapture>(
        connection,
        ext_foreign_toplevel_image_capture_source_manager_v1_create_source(
            connection.toplevelSources(), toplevel.handle.get()),
        cursor);
}

std::uint64_t windowId(const Toplevel& toplevel) {
    return std::max<std::uint64_t>(
        1, std::hash<std::string>{}(toplevel.identifier)); // 0 means "none".
}

Result<std::unique_ptr<IFrameGrabber>> DesktopGrabber::create(const CaptureTarget& target,
                                                              bool cursor) {
    auto connection = WaylandConnection::open();
    if (!connection) {
        return connection.error();
    }
    std::unique_ptr<DesktopGrabber> self(new DesktopGrabber(std::move(*connection)));
    const auto monitors = self->connection_->monitors();
    Rect bounds;
    for (const auto& monitor : monitors) {
        bounds = bounds.united(monitor.geometry);
    }
    self->area_ = bounds;
    if (target.kind == TargetKind::Region) {
        self->area_ = target.region.intersected(bounds);
    } else if (target.kind == TargetKind::Monitor) {
        const auto match = std::find_if(monitors.begin(), monitors.end(), [&target](const auto& m) {
            return target.monitor.empty() ? m.primary : m.name == target.monitor;
        });
        if (match == monitors.end()) {
            return Error(ErrorCode::SourceUnavailable,
                         "monitor '" + target.monitor + "' is not connected");
        }
        self->area_ = match->geometry;
    }
    if (self->area_.empty()) {
        return Error(ErrorCode::InvalidArgument, "the capture area is outside the desktop");
    }
    for (const auto& output : self->connection_->outputs()) {
        if (!output->geometry.intersected(self->area_).empty()) {
            self->tiles_.push_back(
                {self->connection_->hasExtOutputs()
                     ? captureWithExt(*self->connection_, *output, cursor)
                     : captureWithScreencopy(*self->connection_, *output, cursor),
                 output->geometry});
        }
    }
    return std::unique_ptr<IFrameGrabber>(std::move(self));
}

Result<std::optional<FrameView>> DesktopGrabber::grab() {
    bool changed = false;
    for (const auto& tile : tiles_) {
        const auto updated = tile.capture->update();
        if (!updated) {
            return updated.error();
        }
        changed = changed || *updated;
    }
    if (!changed) {
        return std::optional<FrameView>();
    }
    const auto timestamp = Clock::now();
    if (tiles_.size() == 1 && tiles_[0].geometry == area_ &&
        tiles_[0].capture->transform() == Transform::Normal) {
        FrameView view = tiles_[0].capture->view(); // Common case: no copy.
        view.timestamp = timestamp;
        view.format =
            isBgr(view.format) ? PixelFormat::BGRx : PixelFormat::RGBx; // Outputs are opaque.
        return std::optional(view);
    }
    if (scale_ == 0.0) {
        for (const auto& tile : tiles_) {
            const Size upright = uprightSize(tile.capture->view().size, tile.capture->transform());
            scale_ = std::max(scale_, static_cast<double>(upright.width) / tile.geometry.width);
        }
    }
    const Size pixels{static_cast<int>(std::lround(area_.width * scale_)),
                      static_cast<int>(std::lround(area_.height * scale_))};
    if (picture_.size() != pixels) {
        picture_ = Image(pixels, PixelFormat::BGRx); // Gaps between monitors stay black.
    }
    for (const auto& tile : tiles_) {
        const auto at = [this](int logical, int origin) {
            return static_cast<int>(std::lround((logical - origin) * scale_));
        };
        const int left = at(tile.geometry.x, area_.x);
        const int top = at(tile.geometry.y, area_.y);
        blit(picture_.canvas(), tile.capture->view(), tile.capture->transform(),
             {left, top, at(tile.geometry.right(), area_.x) - left,
              at(tile.geometry.bottom(), area_.y) - top});
    }
    FrameView view = picture_.view();
    view.timestamp = timestamp;
    return std::optional(view);
}

Result<std::unique_ptr<IFrameGrabber>> ToplevelGrabber::create(std::uint64_t window, bool cursor) {
    auto connection = WaylandConnection::open();
    if (!connection) {
        return connection.error();
    }
    if (!(*connection)->hasExtToplevels()) {
        return Error(ErrorCode::UnsupportedFeature, "the compositor cannot capture single windows");
    }
    std::unique_ptr<ToplevelGrabber> self(new ToplevelGrabber(std::move(*connection)));
    for (const auto& toplevel : self->connection_->toplevels()) {
        if (windowId(*toplevel) == window) {
            self->toplevel_ = toplevel.get();
            self->capture_ = captureWithExt(*self->connection_, *toplevel, cursor);
            return std::unique_ptr<IFrameGrabber>(std::move(self));
        }
    }
    return Error(ErrorCode::SourceUnavailable, "the window no longer exists");
}

Result<std::optional<FrameView>> ToplevelGrabber::grab() {
    const auto updated = capture_->update();
    if (!updated) {
        return updated.error();
    }
    if (!*updated) {
        return std::optional<FrameView>();
    }
    FrameView view = capture_->view();
    if (capture_->transform() != Transform::Normal) {
        const Size upright = uprightSize(view.size, capture_->transform());
        if (picture_.size() != upright) {
            picture_ = Image(upright, PixelFormat::BGRA);
        }
        blit(picture_.canvas(), view, capture_->transform(), {0, 0, upright.width, upright.height});
        view = picture_.view();
    }
    view.timestamp = Clock::now();
    return std::optional(view);
}

} // namespace lcs::wayland
