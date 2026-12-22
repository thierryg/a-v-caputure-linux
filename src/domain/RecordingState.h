// SPDX-License-Identifier: MIT
/// \file RecordingState.h
/// \brief Recording life cycle (State pattern, table-driven) and its pausable clock.
#pragma once

#include "domain/Image.h"

#include <optional>
#include <string_view>

namespace lcs {

enum class RecordingState { Idle, Starting, Recording, Paused, Stopping };
enum class RecordingEvent { Start, Started, Pause, Resume, Stop, Finished, Fail };

[[nodiscard]] std::string_view toString(RecordingState state) noexcept;
[[nodiscard]] std::string_view toString(RecordingEvent event) noexcept;

/// Pure transition function: \return the next state, or nothing when the event is illegal.
[[nodiscard]] std::optional<RecordingState> nextState(RecordingState state,
                                                      RecordingEvent event) noexcept;

/// Measures recorded time, excluding pauses. Not thread-safe; the owner serializes access.
class RecordingClock {
public:
    void start(Clock::time_point now) {
        origin_ = now;
        pausedAt_.reset();
    }
    void pause(Clock::time_point now) {
        if (!pausedAt_) {
            pausedAt_ = now;
        }
    }
    void resume(Clock::time_point now) {
        if (pausedAt_) {
            origin_ += now - *pausedAt_; // Shift the origin so that the pause vanishes.
            pausedAt_.reset();
        }
    }
    [[nodiscard]] Clock::duration elapsed(Clock::time_point now) const {
        return (pausedAt_ ? *pausedAt_ : now) - origin_;
    }

private:
    Clock::time_point origin_{};
    std::optional<Clock::time_point> pausedAt_;
};

} // namespace lcs
