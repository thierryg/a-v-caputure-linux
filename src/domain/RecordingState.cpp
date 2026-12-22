// SPDX-License-Identifier: MIT
#include "domain/RecordingState.h"

namespace lcs {

std::string_view toString(RecordingState state) noexcept {
    switch (state) {
    case RecordingState::Idle:
        return "idle";
    case RecordingState::Starting:
        return "starting";
    case RecordingState::Recording:
        return "recording";
    case RecordingState::Paused:
        return "paused";
    case RecordingState::Stopping:
        return "stopping";
    }
    return "idle";
}

std::string_view toString(RecordingEvent event) noexcept {
    switch (event) {
    case RecordingEvent::Start:
        return "start";
    case RecordingEvent::Started:
        return "started";
    case RecordingEvent::Pause:
        return "pause";
    case RecordingEvent::Resume:
        return "resume";
    case RecordingEvent::Stop:
        return "stop";
    case RecordingEvent::Finished:
        return "finished";
    case RecordingEvent::Fail:
        return "fail";
    }
    return "start";
}

std::optional<RecordingState> nextState(RecordingState state, RecordingEvent event) noexcept {
    using S = RecordingState;
    using E = RecordingEvent;
    if (event == E::Fail) {
        return state == S::Idle ? std::nullopt : std::optional(S::Idle);
    }
    switch (state) {
    case S::Idle:
        if (event == E::Start)
            return S::Starting;
        break;
    case S::Starting:
        if (event == E::Started)
            return S::Recording;
        if (event == E::Stop)
            return S::Stopping;
        break;
    case S::Recording:
        if (event == E::Pause)
            return S::Paused;
        if (event == E::Stop)
            return S::Stopping;
        break;
    case S::Paused:
        if (event == E::Resume)
            return S::Recording;
        if (event == E::Stop)
            return S::Stopping;
        break;
    case S::Stopping:
        if (event == E::Finished)
            return S::Idle;
        break;
    }
    return std::nullopt;
}

} // namespace lcs
