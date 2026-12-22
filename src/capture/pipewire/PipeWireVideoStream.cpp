// SPDX-License-Identifier: MIT
#include "capture/pipewire/PipeWireVideoStream.h"

#include "core/Logger.h"
#include "core/ProjectInfo.h"

#include <array>
#include <chrono>
#include <fcntl.h>
// PipeWire's C headers use C-style casts and pedantic extensions.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wpedantic"
#pragma GCC diagnostic ignored "-Wold-style-cast"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#include <pipewire/pipewire.h>
#include <spa/debug/types.h>
#include <spa/param/video/format-utils.h>
#include <spa/param/video/type-info.h>
#pragma GCC diagnostic pop

namespace lcs {
namespace {

constexpr auto kFirstFrameTimeout = std::chrono::seconds(10);
/// Some compositors send nothing until the picture changes; see FirstFrame::BlackIfStatic.
constexpr auto kStaticScreenDelay = std::chrono::milliseconds(1500);
constexpr int kMaxDimension = 16384;
constexpr std::uint32_t kPodBufferBytes = 2048;

struct LoopDeleter {
    void operator()(pw_thread_loop* loop) const noexcept { pw_thread_loop_destroy(loop); }
};

class LoopLock {
public:
    explicit LoopLock(pw_thread_loop* loop) : loop_(loop) { pw_thread_loop_lock(loop_); }
    ~LoopLock() { pw_thread_loop_unlock(loop_); }
    LoopLock(const LoopLock&) = delete;
    LoopLock& operator=(const LoopLock&) = delete;

private:
    pw_thread_loop* loop_;
};

std::optional<PixelFormat> pixelFormatOf(spa_video_format format) {
    switch (format) {
    case SPA_VIDEO_FORMAT_BGRx:
        return PixelFormat::BGRx;
    case SPA_VIDEO_FORMAT_BGRA:
        return PixelFormat::BGRA;
    case SPA_VIDEO_FORMAT_RGBx:
        return PixelFormat::RGBx;
    case SPA_VIDEO_FORMAT_RGBA:
        return PixelFormat::RGBA;
    default:
        return std::nullopt;
    }
}

} // namespace

class PipeWireVideoStream::Impl {
public:
    Impl() { pw_init(nullptr, nullptr); }
    ~Impl() {
        stop();
        pw_deinit();
    }
    Impl(const Impl&) = delete;
    Impl& operator=(const Impl&) = delete;

    Result<VideoStreamInfo> start(UniqueFd remote, std::uint32_t nodeId, int framesPerSecond,
                                  IFrameSink& sink, FirstFrame policy,
                                  const std::stop_token& stop) {
        this->stop();
        sink_ = &sink;
        failure_.reset();
        size_ = {};
        negotiated_ = {};
        live_ = false;
        loop_.reset(pw_thread_loop_new("lcs-pipewire", nullptr));
        if (!loop_) {
            return Error(ErrorCode::PipeWireUnavailable, "cannot create the PipeWire loop");
        }
        context_ = pw_context_new(pw_thread_loop_get_loop(loop_.get()), nullptr, 0);
        if (!context_ || pw_thread_loop_start(loop_.get()) < 0) {
            return Error(ErrorCode::PipeWireUnavailable, "cannot start the PipeWire loop");
        }

        const LoopLock lock(loop_.get());
        // pw_context_connect_fd takes ownership of the descriptor.
        core_ = remote.valid() ? pw_context_connect_fd(context_, remote.release(), nullptr, 0)
                               : pw_context_connect(context_, nullptr, 0);
        if (!core_) {
            return Error(ErrorCode::PipeWireUnavailable, "cannot connect to PipeWire");
        }
        stream_ = pw_stream_new(core_, project::kName,
                                pw_properties_new(PW_KEY_MEDIA_TYPE, "Video", PW_KEY_MEDIA_CATEGORY,
                                                  "Capture", PW_KEY_MEDIA_ROLE, "Screen", nullptr));
        if (!stream_) {
            return Error(ErrorCode::PipeWireUnavailable, "cannot create a PipeWire stream");
        }
        pw_stream_add_listener(stream_, &listener_, &kEvents, this);

        std::array<std::uint8_t, kPodBufferBytes> storage{};
        spa_pod_builder builder = SPA_POD_BUILDER_INIT(storage.data(), kPodBufferBytes);
        const spa_pod* format = buildFormat(builder, framesPerSecond);
        const auto flags =
            static_cast<pw_stream_flags>(PW_STREAM_FLAG_AUTOCONNECT | PW_STREAM_FLAG_MAP_BUFFERS |
                                         PW_STREAM_FLAG_DONT_RECONNECT);
        if (pw_stream_connect(stream_, PW_DIRECTION_INPUT, nodeId, flags, &format, 1) < 0) {
            return Error(ErrorCode::PipeWireUnavailable, "cannot connect the PipeWire stream");
        }
        const auto deadline = Clock::now() + kFirstFrameTimeout;
        const auto staticDeadline = Clock::now() + kStaticScreenDelay;
        while (!live_ && !failure_) {
            if (stop.stop_requested()) {
                return Error(ErrorCode::Cancelled, "the capture was cancelled");
            }
            if (Clock::now() > deadline) {
                return Error(ErrorCode::Timeout, "PipeWire delivered no video frame");
            }
            if (policy == FirstFrame::BlackIfStatic && !negotiated_.empty() &&
                Clock::now() > staticDeadline) {
                logInfo("capture.pipewire", "the screen is static; starting with a black frame");
                const Image black(negotiated_, PixelFormat::BGRx);
                FrameView view = black.view();
                view.timestamp = Clock::now();
                size_ = negotiated_;
                live_ = true;
                sink_->onFrame(view); // The loop lock keeps real frames out until this returns.
                break;
            }
            pw_thread_loop_timed_wait(loop_.get(), 1);
        }
        if (failure_) {
            return *failure_;
        }
        return VideoStreamInfo{size_};
    }

    void stop() {
        if (!loop_) {
            return;
        }
        // Joining the loop thread first guarantees that no callback is running.
        pw_thread_loop_stop(loop_.get());
        if (stream_) {
            spa_hook_remove(&listener_);
            pw_stream_destroy(stream_);
            stream_ = nullptr;
        }
        if (core_) {
            pw_core_disconnect(core_);
            core_ = nullptr;
        }
        if (context_) {
            pw_context_destroy(context_);
            context_ = nullptr;
        }
        loop_.reset();
    }

private:
    /// Offers packed 32-bit formats at any size and a frame rate up to the requested one.
    static const spa_pod* buildFormat(spa_pod_builder& builder, int framesPerSecond) {
        const spa_rectangle defaultSize = SPA_RECTANGLE(1920, 1080);
        const spa_rectangle minimumSize = SPA_RECTANGLE(1, 1);
        const spa_rectangle maximumSize = SPA_RECTANGLE(kMaxDimension, kMaxDimension);
        // 0/1 = variable rate, which is what compositors deliver.
        const spa_fraction variable = SPA_FRACTION(0, 1);
        const spa_fraction preferred = SPA_FRACTION(static_cast<std::uint32_t>(framesPerSecond), 1);
        const spa_fraction maximum = SPA_FRACTION(1000, 1);
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wold-style-cast"
#pragma GCC diagnostic ignored "-Wpedantic"
        spa_pod_frame frame{};
        spa_pod_builder_push_object(&builder, &frame, SPA_TYPE_OBJECT_Format, SPA_PARAM_EnumFormat);
        spa_pod_builder_add(
            &builder, SPA_FORMAT_mediaType, SPA_POD_Id(SPA_MEDIA_TYPE_video),
            SPA_FORMAT_mediaSubtype, SPA_POD_Id(SPA_MEDIA_SUBTYPE_raw), SPA_FORMAT_VIDEO_format,
            SPA_POD_CHOICE_ENUM_Id(5, SPA_VIDEO_FORMAT_BGRx, SPA_VIDEO_FORMAT_BGRx,
                                   SPA_VIDEO_FORMAT_BGRA, SPA_VIDEO_FORMAT_RGBx,
                                   SPA_VIDEO_FORMAT_RGBA),
            SPA_FORMAT_VIDEO_size,
            SPA_POD_CHOICE_RANGE_Rectangle(&defaultSize, &minimumSize, &maximumSize),
            SPA_FORMAT_VIDEO_framerate, SPA_POD_Fraction(&variable), SPA_FORMAT_VIDEO_maxFramerate,
            SPA_POD_CHOICE_RANGE_Fraction(&preferred, &variable, &maximum), 0);
        return static_cast<const spa_pod*>(spa_pod_builder_pop(&builder, &frame));
#pragma GCC diagnostic pop
    }

    void onParamChanged(std::uint32_t id, const spa_pod* param) {
        if (!param || id != SPA_PARAM_Format) {
            return;
        }
        spa_video_info_raw info{};
        if (spa_format_video_raw_parse(param, &info) < 0) {
            fail(Error(ErrorCode::UnsupportedFeature, "cannot parse the negotiated video format"));
            return;
        }
        const auto format = pixelFormatOf(info.format);
        if (!format) {
            fail(Error(ErrorCode::UnsupportedFeature, "the producer chose an unsupported format"));
            return;
        }
        format_ = *format;
        negotiated_ = {static_cast<int>(info.size.width), static_cast<int>(info.size.height)};
        logInfo("capture.pipewire", "video format negotiated",
                {{"size", std::to_string(info.size.width) + "x" + std::to_string(info.size.height)},
                 {"maxFps", std::to_string(info.max_framerate.num)}});

        std::array<std::uint8_t, kPodBufferBytes> storage{};
        spa_pod_builder builder = SPA_POD_BUILDER_INIT(storage.data(), kPodBufferBytes);
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wold-style-cast"
#pragma GCC diagnostic ignored "-Wpedantic"
        // CPU-mappable memory only: importing DMA-BUFs would require EGL and
        // modifier negotiation (docs/PIPEWIRE_ARCHITECTURE.md).
        const std::array<const spa_pod*, 3> params{
            static_cast<const spa_pod*>(spa_pod_builder_add_object(
                &builder, SPA_TYPE_OBJECT_ParamBuffers, SPA_PARAM_Buffers,
                SPA_PARAM_BUFFERS_buffers, SPA_POD_CHOICE_RANGE_Int(8, 2, 16),
                SPA_PARAM_BUFFERS_dataType,
                SPA_POD_CHOICE_FLAGS_Int((1 << SPA_DATA_MemPtr) | (1 << SPA_DATA_MemFd)))),
            static_cast<const spa_pod*>(spa_pod_builder_add_object(
                &builder, SPA_TYPE_OBJECT_ParamMeta, SPA_PARAM_Meta, SPA_PARAM_META_type,
                SPA_POD_Id(SPA_META_Header), SPA_PARAM_META_size,
                SPA_POD_Int(static_cast<int>(sizeof(spa_meta_header))))),
            static_cast<const spa_pod*>(spa_pod_builder_add_object(
                &builder, SPA_TYPE_OBJECT_ParamMeta, SPA_PARAM_Meta, SPA_PARAM_META_type,
                SPA_POD_Id(SPA_META_VideoCrop), SPA_PARAM_META_size,
                SPA_POD_Int(static_cast<int>(sizeof(spa_meta_region)))))};
#pragma GCC diagnostic pop
        pw_stream_update_params(stream_, const_cast<const spa_pod**>(params.data()),
                                static_cast<std::uint32_t>(params.size()));
    }

    void onProcess() {
        // Keep only the newest buffer; older ones are already obsolete.
        pw_buffer* newest = nullptr;
        while (pw_buffer* candidate = pw_stream_dequeue_buffer(stream_)) {
            if (newest) {
                pw_stream_queue_buffer(stream_, newest);
            }
            newest = candidate;
        }
        if (newest) {
            deliver(*newest->buffer);
            pw_stream_queue_buffer(stream_, newest);
        }
    }

    void deliver(const spa_buffer& buffer) {
        if (buffer.n_datas == 0 || !buffer.datas[0].data || !buffer.datas[0].chunk) {
            return;
        }
        const spa_data& plane = buffer.datas[0];
        const auto* header = static_cast<const spa_meta_header*>(
            spa_buffer_find_meta_data(&buffer, SPA_META_Header, sizeof(spa_meta_header)));
        const bool corrupted = (plane.chunk->flags & SPA_CHUNK_FLAG_CORRUPTED) != 0 ||
                               (header && (header->flags & SPA_META_HEADER_FLAG_CORRUPTED) != 0);
        // Size 0 marks buffers that carry only metadata, such as a cursor move.
        if (corrupted || plane.chunk->size == 0 || plane.chunk->stride <= 0 ||
            negotiated_.empty()) {
            return;
        }
        const auto stride = static_cast<std::size_t>(plane.chunk->stride);
        const std::size_t offset = plane.chunk->offset;
        const std::size_t needed = offset + stride * static_cast<std::size_t>(negotiated_.height);
        if (needed > plane.maxsize ||
            stride < static_cast<std::size_t>(negotiated_.width) * kBytesPerPixel) {
            logWarning("capture.pipewire", "ignored a buffer with inconsistent geometry");
            return;
        }
        FrameView view{static_cast<const std::uint8_t*>(plane.data) + offset, negotiated_, stride,
                       format_, Clock::now()};
        const auto* crop = static_cast<const spa_meta_region*>(
            spa_buffer_find_meta_data(&buffer, SPA_META_VideoCrop, sizeof(spa_meta_region)));
        if (crop && spa_meta_region_is_valid(crop)) {
            const Rect area = Rect{crop->region.position.x, crop->region.position.y,
                                   static_cast<int>(crop->region.size.width),
                                   static_cast<int>(crop->region.size.height)}
                                  .intersected({0, 0, negotiated_.width, negotiated_.height});
            if (!area.empty()) {
                view = view.cropped(area);
            }
        }
        if (!live_) {
            size_ = view.size;
            live_ = true;
            pw_thread_loop_signal(loop_.get(), false);
        }
        sink_->onFrame(view);
    }

    void onStateChanged(pw_stream_state state, const char* error) {
        logDebug("capture.pipewire", "stream state changed",
                 {{"state", pw_stream_state_as_string(state)}});
        if (state == PW_STREAM_STATE_ERROR) {
            fail(Error(live_ ? ErrorCode::SourceLost : ErrorCode::PipeWireUnavailable,
                       std::string("PipeWire stream error: ") + (error ? error : "unknown")));
        } else if (state == PW_STREAM_STATE_UNCONNECTED && live_) {
            fail(Error(ErrorCode::SourceLost, "the PipeWire stream was disconnected"));
        }
    }

    void fail(Error error) {
        if (failure_) {
            return;
        }
        failure_ = std::move(error);
        pw_thread_loop_signal(loop_.get(), false);
        if (live_) {
            sink_->onStreamEnded(*failure_);
        }
    }

    static const pw_stream_events kEvents;

    std::unique_ptr<pw_thread_loop, LoopDeleter> loop_;
    pw_context* context_ = nullptr;
    pw_core* core_ = nullptr;
    pw_stream* stream_ = nullptr;
    spa_hook listener_{};
    IFrameSink* sink_ = nullptr;

    // Accessed on the loop thread, or by start() while holding the loop lock.
    PixelFormat format_ = PixelFormat::BGRx;
    Size negotiated_;
    Size size_;
    bool live_ = false;
    std::optional<Error> failure_;
};

const pw_stream_events PipeWireVideoStream::Impl::kEvents = [] {
    pw_stream_events events{};
    events.version = PW_VERSION_STREAM_EVENTS;
    events.state_changed = [](void* self, pw_stream_state, pw_stream_state state,
                              const char* error) {
        static_cast<Impl*>(self)->onStateChanged(state, error);
    };
    events.param_changed = [](void* self, std::uint32_t id, const spa_pod* param) {
        static_cast<Impl*>(self)->onParamChanged(id, param);
    };
    events.process = [](void* self) { static_cast<Impl*>(self)->onProcess(); };
    return events;
}();

PipeWireVideoStream::PipeWireVideoStream() : impl_(std::make_unique<Impl>()) {}
PipeWireVideoStream::~PipeWireVideoStream() = default;

Result<VideoStreamInfo> PipeWireVideoStream::start(UniqueFd remote, std::uint32_t nodeId,
                                                   int framesPerSecond, IFrameSink& sink,
                                                   FirstFrame policy, std::stop_token stop) {
    auto result = impl_->start(std::move(remote), nodeId, framesPerSecond, sink, policy, stop);
    if (!result) {
        impl_->stop();
    }
    return result;
}

void PipeWireVideoStream::stop() {
    impl_->stop();
}

std::string PipeWireVideoStream::libraryVersion() {
    return pw_get_library_version();
}

} // namespace lcs
