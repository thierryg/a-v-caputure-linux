// SPDX-License-Identifier: MIT
/// \file PacedVideoCapture.h
/// \brief Turns a pull-style frame grabber into a push-style IVideoCapture.
#pragma once

#include "capture/interfaces/CaptureBackend.h"

#include <functional>
#include <optional>
#include <thread>

namespace lcs {

/// Synchronous frame acquisition, confined to one thread at a time.
class IFrameGrabber {
public:
    virtual ~IFrameGrabber() = default;
    /// \return the current content, valid until the next call; nothing if it is
    /// unchanged since the previous call. The first call always yields a frame.
    [[nodiscard]] virtual Result<std::optional<FrameView>> grab() = 0;
};

/// Calls a grabber at a fixed rate on its own thread (Template Method for the
/// X11 and native Wayland backends, which differ only in the grabber).
class PacedVideoCapture final : public IVideoCapture {
public:
    using GrabberFactory =
        std::function<Result<std::unique_ptr<IFrameGrabber>>(const VideoCaptureRequest&)>;

    explicit PacedVideoCapture(GrabberFactory factory) : factory_(std::move(factory)) {}
    ~PacedVideoCapture() override { PacedVideoCapture::stop(); }

    Result<VideoStreamInfo> start(const VideoCaptureRequest& request, IFrameSink& sink,
                                  std::stop_token stop) override;
    void stop() override;

private:
    static void run(const std::stop_token& stop, IFrameGrabber& grabber, IFrameSink& sink,
                    std::chrono::nanoseconds interval);
    GrabberFactory factory_;
    std::jthread thread_;
};

} // namespace lcs
