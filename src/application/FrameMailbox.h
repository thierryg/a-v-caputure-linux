// SPDX-License-Identifier: MIT
/// \file FrameMailbox.h
/// \brief Latest-value hand-off between the capture thread and the encoding thread.
#pragma once

#include "capture/interfaces/CaptureBackend.h"

#include <mutex>
#include <optional>

namespace lcs {

/// Triple buffer: the producer never waits for the encoder, and a slow encoder
/// always receives the newest frame. Three images circulate without reallocation.
class FrameMailbox final : public IFrameSink {
public:
    void onFrame(const FrameView& frame) override {
        writing_.assign(frame); // Only the producer touches this buffer.
        const std::lock_guard lock(mutex_);
        std::swap(writing_, pending_);
        fresh_ = true;
    }
    void onStreamEnded(const Error& reason) override {
        const std::lock_guard lock(mutex_);
        ended_ = reason;
    }

    /// \return the newest unseen frame, or nullptr. Valid until the next call.
    [[nodiscard]] const Image* take() {
        const std::lock_guard lock(mutex_);
        if (!fresh_) {
            return nullptr;
        }
        std::swap(pending_, reading_);
        fresh_ = false;
        return &reading_;
    }
    [[nodiscard]] std::optional<Error> endReason() const {
        const std::lock_guard lock(mutex_);
        return ended_;
    }

private:
    mutable std::mutex mutex_;
    Image writing_;
    Image pending_;
    Image reading_;
    bool fresh_ = false;
    std::optional<Error> ended_;
};

} // namespace lcs
