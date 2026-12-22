// SPDX-License-Identifier: MIT
#include "capture/x11/X11FrameGrabber.h"

#include "core/Logger.h"

#include <algorithm>
#include <bit>
#include <sys/ipc.h>
#include <sys/shm.h>

namespace lcs::x11 {
namespace {

constexpr int kRingRadius = 22;
constexpr int kRingThickness = 4;
constexpr std::uint8_t kDepthOpaque = 24;
constexpr std::uint8_t kDepthAlpha = 32;

} // namespace

Result<std::unique_ptr<X11FrameGrabber>> X11FrameGrabber::create(const std::string& display,
                                                                 const CaptureTarget& target,
                                                                 const GrabOptions& options) {
    static_assert(std::endian::native == std::endian::little,
                  "the X11 backend assumes BGRx byte order");
    auto connection = XcbConnection::open(display);
    if (!connection) {
        return connection.error();
    }
    std::unique_ptr<X11FrameGrabber> grabber(
        new X11FrameGrabber(std::move(connection).value(), options));
    if (const Status status = grabber->bind(target); !status) {
        return status.error();
    }
    return grabber;
}

X11FrameGrabber::~X11FrameGrabber() {
    releasePixmap();
    releaseSegment();
}

Status X11FrameGrabber::bind(const CaptureTarget& target) {
    const auto root = x_->rootGeometry();
    if (!root) {
        return root.error();
    }
    switch (target.kind) {
    case TargetKind::Desktop:
        area_ = *root;
        return {};
    case TargetKind::Region:
        area_ = target.region.intersected(*root);
        if (area_.empty()) {
            return Error(ErrorCode::InvalidArgument,
                         "region " + toString(target.region) + " is outside the desktop");
        }
        return {};
    case TargetKind::Monitor: {
        const auto monitors = queryMonitors(*x_);
        if (!monitors) {
            return monitors.error();
        }
        const auto match = std::find_if(monitors->begin(), monitors->end(), [&](const auto& m) {
            return target.monitor.empty() ? m.primary : m.name == target.monitor;
        });
        if (match == monitors->end()) {
            return Error(ErrorCode::SourceUnavailable,
                         "monitor '" + target.monitor + "' is not connected");
        }
        area_ = match->geometry.intersected(*root);
        return {};
    }
    case TargetKind::Window:
    case TargetKind::ActiveWindow:
        break;
    }
    window_ = static_cast<xcb_window_t>(target.window);
    if (window_ == XCB_WINDOW_NONE) {
        return Error(ErrorCode::InvalidArgument, "no window was selected");
    }
    if (!x_->extensions().composite) {
        return Error(ErrorCode::UnsupportedFeature, "the X server lacks the Composite extension");
    }
    return refreshWindow();
}

Status X11FrameGrabber::refreshWindow() {
    const auto current = locateWindow(*x_, window_, options_.decorations);
    if (!current) {
        return current.error();
    }
    if (!current->viewable) {
        return Error(ErrorCode::SourceHidden, "the window is minimized or hidden");
    }
    const bool sameBuffer = pixmap_ != XCB_PIXMAP_NONE &&
                            current->topLevel == placement_.topLevel &&
                            current->frame.size() == placement_.frame.size();
    if (!sameBuffer) {
        releasePixmap();
        // Automatic redirection is reference counted by the server and is
        // compatible with a running compositing manager.
        if (current->topLevel != placement_.topLevel) {
            xcb_composite_redirect_window(x_->get(), current->topLevel,
                                          XCB_COMPOSITE_REDIRECT_AUTOMATIC);
        }
        pixmap_ = xcb_generate_id(x_->get());
        if (xcb_generic_error_t* error = xcb_request_check(
                x_->get(),
                xcb_composite_name_window_pixmap_checked(x_->get(), current->topLevel, pixmap_))) {
            pixmap_ = XCB_PIXMAP_NONE;
            return toError(error, ErrorCode::SourceUnavailable, "cannot access the window buffer");
        }
    }
    placement_ = *current;
    return {};
}

void X11FrameGrabber::releasePixmap() noexcept {
    if (pixmap_ != XCB_PIXMAP_NONE) {
        xcb_free_pixmap(x_->get(), pixmap_);
        pixmap_ = XCB_PIXMAP_NONE;
    }
}

void X11FrameGrabber::releaseSegment() noexcept {
    if (shared_) {
        xcb_shm_detach(x_->get(), segment_);
        xcb_flush(x_->get());
        ::shmdt(shared_);
        shared_ = nullptr;
        sharedBytes_ = 0;
    }
}

Status X11FrameGrabber::ensureSegment(std::size_t bytes) {
    if (sharedBytes_ >= bytes) {
        return {};
    }
    releaseSegment();
    constexpr int kOwnerOnly = 0600;
    const int id = ::shmget(IPC_PRIVATE, bytes, IPC_CREAT | kOwnerOnly);
    if (id < 0) {
        return Error(ErrorCode::Internal, "cannot allocate shared memory");
    }
    void* memory = ::shmat(id, nullptr, 0);
    segment_ = xcb_generate_id(x_->get());
    xcb_generic_error_t* error = nullptr;
    const bool mapped = memory != reinterpret_cast<void*>(-1);
    if (mapped) {
        error =
            xcb_request_check(x_->get(), xcb_shm_attach_checked(x_->get(), segment_,
                                                                static_cast<std::uint32_t>(id), 0));
    }
    // Marked for deletion immediately: the kernel frees it even after a crash.
    ::shmctl(id, IPC_RMID, nullptr);
    if (!mapped || error) {
        if (mapped) {
            ::shmdt(memory);
        }
        return error
                   ? toError(error, ErrorCode::Internal, "the X server cannot attach shared memory")
                   : Error(ErrorCode::Internal, "cannot map shared memory");
    }
    shared_ = static_cast<std::uint8_t*>(memory);
    sharedBytes_ = bytes;
    return {};
}

Status X11FrameGrabber::readPixels(xcb_drawable_t drawable, const Rect& area) {
    constexpr std::uint32_t kAllPlanes = ~0U;
    const auto x = static_cast<std::int16_t>(area.x);
    const auto y = static_cast<std::int16_t>(area.y);
    const auto w = static_cast<std::uint16_t>(area.width);
    const auto h = static_cast<std::uint16_t>(area.height);
    const std::size_t bytes = static_cast<std::size_t>(area.width) *
                              static_cast<std::size_t>(area.height) * kBytesPerPixel;
    std::uint8_t depth = 0;
    xcb_generic_error_t* error = nullptr;

    bool useShm = x_->extensions().shm;
    if (useShm) {
        if (const Status status = ensureSegment(bytes); !status) {
            // Typical for remote displays and containers: use the socket instead.
            logWarning("capture.x11", "MIT-SHM is unusable; falling back to GetImage",
                       {{"reason", status.error().message()}});
            useShm = false;
        }
    }
    if (useShm) {
        const MallocHandle<xcb_shm_get_image_reply_t> reply(
            xcb_shm_get_image_reply(x_->get(),
                                    xcb_shm_get_image(x_->get(), drawable, x, y, w, h, kAllPlanes,
                                                      XCB_IMAGE_FORMAT_Z_PIXMAP, segment_, 0),
                                    &error));
        if (!reply) {
            return toError(error, ErrorCode::SourceLost, "cannot read the source");
        }
        depth = reply->depth;
        pixels_ = shared_;
    } else {
        fallback_.reset(xcb_get_image_reply(
            x_->get(),
            xcb_get_image(x_->get(), XCB_IMAGE_FORMAT_Z_PIXMAP, drawable, x, y, w, h, kAllPlanes),
            &error));
        if (!fallback_) {
            return toError(error, ErrorCode::SourceLost, "cannot read the source");
        }
        if (static_cast<std::size_t>(xcb_get_image_data_length(fallback_.get())) < bytes) {
            return Error(ErrorCode::UnsupportedFeature,
                         "the X server uses an unsupported pixel size");
        }
        depth = fallback_->depth;
        pixels_ = xcb_get_image_data(fallback_.get());
    }
    if (depth != kDepthOpaque && depth != kDepthAlpha) {
        return Error(ErrorCode::UnsupportedFeature,
                     "color depth " + std::to_string(depth) + " is not supported");
    }
    format_ = depth == kDepthAlpha ? PixelFormat::BGRA : PixelFormat::BGRx;
    return {};
}

void X11FrameGrabber::drawPointer(const Canvas& canvas, Point origin) {
    if (options_.highlightClicks) {
        const MallocHandle<xcb_query_pointer_reply_t> pointer(
            xcb_query_pointer_reply(x_->get(), xcb_query_pointer(x_->get(), x_->root()), nullptr));
        constexpr int kButtons =
            XCB_KEY_BUT_MASK_BUTTON_1 | XCB_KEY_BUT_MASK_BUTTON_2 | XCB_KEY_BUT_MASK_BUTTON_3;
        if (pointer && (pointer->mask & kButtons) != 0) {
            drawRing(canvas, {pointer->root_x - origin.x, pointer->root_y - origin.y}, kRingRadius,
                     kRingThickness, 0xff, 0xc1, 0x07);
        }
    }
    if (options_.cursor && x_->extensions().xfixes) {
        const MallocHandle<xcb_xfixes_get_cursor_image_reply_t> cursor(
            xcb_xfixes_get_cursor_image_reply(x_->get(), xcb_xfixes_get_cursor_image(x_->get()),
                                              nullptr));
        if (cursor) {
            blendPremultiplied(
                canvas, xcb_xfixes_get_cursor_image_cursor_image(cursor.get()),
                {cursor->width, cursor->height},
                {cursor->x - cursor->xhot - origin.x, cursor->y - cursor->yhot - origin.y});
        }
    }
}

Result<std::optional<FrameView>> X11FrameGrabber::grab() {
    Rect area = area_;
    Point origin{area.x, area.y};
    xcb_drawable_t drawable = x_->root();
    if (window_ != XCB_WINDOW_NONE) {
        if (const Status status = refreshWindow(); !status) {
            return status.error();
        }
        area = placement_.visible;
        origin = {placement_.frame.x + area.x, placement_.frame.y + area.y};
        drawable = pixmap_;
    }
    const auto timestamp = Clock::now();
    if (const Status status = readPixels(drawable, area); !status) {
        return status.error();
    }
    const Canvas canvas{pixels_, area.size(), static_cast<std::size_t>(area.width) * kBytesPerPixel,
                        format_};
    drawPointer(canvas, origin);
    return std::optional(
        FrameView{canvas.data, canvas.size, canvas.stride, canvas.format, timestamp});
}

} // namespace lcs::x11
