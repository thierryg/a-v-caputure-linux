// SPDX-License-Identifier: MIT
/// \file PipeWireVideoStream.h
/// \brief Consumer of one PipeWire video node.
#pragma once

#include "capture/interfaces/CaptureBackend.h"
#include "core/Handle.h"

namespace lcs {

/// What start() does when the producer negotiates a format but sends no picture.
/// wlroots compositors send the first frame only when something on the screen changes.
enum class FirstFrame {
    Required,     ///< Wait, then fail: for still images, which must show the real content.
    BlackIfStatic ///< Begin with a black frame, so that a recording starts without delay.
};

/// Connects to a node and forwards frames to an IFrameSink.
///
/// Buffers stay owned by PipeWire: each one is dequeued, mapped, handed to the
/// sink as a view, and queued back before the process callback returns.
class PipeWireVideoStream {
public:
    PipeWireVideoStream();
    ~PipeWireVideoStream();
    PipeWireVideoStream(const PipeWireVideoStream&) = delete;
    PipeWireVideoStream& operator=(const PipeWireVideoStream&) = delete;

    /// \param remote descriptor from OpenPipeWireRemote; invalid = the session daemon.
    /// Blocks until the first frame arrives or \p stop is requested.
    [[nodiscard]] Result<VideoStreamInfo> start(UniqueFd remote, std::uint32_t nodeId,
                                                int framesPerSecond, IFrameSink& sink,
                                                FirstFrame policy, std::stop_token stop);
    void stop();

    /// Library version string, for diagnostics.
    [[nodiscard]] static std::string libraryVersion();

private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace lcs
