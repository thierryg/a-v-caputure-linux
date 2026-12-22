// SPDX-License-Identifier: MIT
#include "capture/PacedVideoCapture.h"

#include <condition_variable>
#include <mutex>

namespace lcs {
namespace {

/// A window may be minimized for a while; tolerate that during a recording.
constexpr auto kHiddenPollInterval = std::chrono::milliseconds(200);

} // namespace

Result<VideoStreamInfo> PacedVideoCapture::start(const VideoCaptureRequest& request,
                                                 IFrameSink& sink, std::stop_token) {
    if (request.framesPerSecond <= 0) {
        return Error(ErrorCode::InvalidArgument, "the frame rate must be positive");
    }
    stop();
    auto grabber = factory_(request);
    if (!grabber) {
        return grabber.error();
    }
    const auto first = (*grabber)->grab();
    if (!first) {
        return first.error();
    }
    if (!first->has_value()) {
        return Error(ErrorCode::Internal, "the grabber delivered no initial frame");
    }
    const VideoStreamInfo info{(*first)->size};
    sink.onFrame(**first);
    thread_ = std::jthread([grabber = std::move(*grabber), &sink,
                            interval = std::chrono::nanoseconds(std::chrono::seconds(1)) /
                                       request.framesPerSecond](const std::stop_token& stopToken) {
        run(stopToken, *grabber, sink, interval);
    });
    return info;
}

void PacedVideoCapture::stop() {
    if (thread_.joinable()) {
        thread_.request_stop();
        thread_.join();
    }
}

void PacedVideoCapture::run(const std::stop_token& stop, IFrameGrabber& grabber, IFrameSink& sink,
                            std::chrono::nanoseconds interval) {
    std::mutex mutex;
    std::condition_variable_any wake;
    // The condition only needs a lock to wait with; nothing is shared.
    // cppcheck-suppress localMutex
    std::unique_lock lock(mutex);
    auto deadline = Clock::now() + interval;
    while (!wake.wait_until(lock, stop, deadline, [&stop] { return stop.stop_requested(); })) {
        const auto frame = grabber.grab();
        if (frame) {
            if (frame->has_value()) {
                sink.onFrame(**frame);
            }
        } else if (frame.error().code() == ErrorCode::SourceHidden) {
            deadline = Clock::now() + kHiddenPollInterval;
            continue; // The recorder keeps repeating the last visible frame.
        } else {
            sink.onStreamEnded(Error(ErrorCode::SourceLost, frame.error().message()));
            return;
        }
        // Skip missed deadlines instead of bursting to catch up.
        deadline = std::max(deadline + interval, Clock::now());
    }
}

} // namespace lcs
