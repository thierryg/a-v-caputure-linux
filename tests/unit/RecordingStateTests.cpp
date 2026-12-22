// SPDX-License-Identifier: MIT
#include "domain/RecordingState.h"

#include <gtest/gtest.h>
#include <map>

namespace lcs {
namespace {

using S = RecordingState;
using E = RecordingEvent;
using namespace std::chrono_literals;

TEST(StateMachine, TransitionTableIsExact) {
    const std::map<std::pair<S, E>, S> allowed{
        {{S::Idle, E::Start}, S::Starting},     {{S::Starting, E::Started}, S::Recording},
        {{S::Starting, E::Stop}, S::Stopping},  {{S::Recording, E::Pause}, S::Paused},
        {{S::Recording, E::Stop}, S::Stopping}, {{S::Paused, E::Resume}, S::Recording},
        {{S::Paused, E::Stop}, S::Stopping},    {{S::Stopping, E::Finished}, S::Idle},
        {{S::Starting, E::Fail}, S::Idle},      {{S::Recording, E::Fail}, S::Idle},
        {{S::Paused, E::Fail}, S::Idle},        {{S::Stopping, E::Fail}, S::Idle}};
    for (const S state : {S::Idle, S::Starting, S::Recording, S::Paused, S::Stopping}) {
        for (const E event :
             {E::Start, E::Started, E::Pause, E::Resume, E::Stop, E::Finished, E::Fail}) {
            const auto expected = allowed.find({state, event});
            const auto actual = nextState(state, event);
            EXPECT_EQ(actual.has_value(), expected != allowed.end())
                << toString(state) << " + " << toString(event);
            if (actual && expected != allowed.end()) {
                EXPECT_EQ(*actual, expected->second);
            }
        }
    }
}

TEST(RecordingClock, ExcludesPauses) {
    RecordingClock clock;
    const Clock::time_point t0{100s};
    clock.start(t0);
    EXPECT_EQ(clock.elapsed(t0 + 5s), 5s);
    clock.pause(t0 + 5s);
    EXPECT_EQ(clock.elapsed(t0 + 60s), 5s);
    clock.resume(t0 + 60s);
    EXPECT_EQ(clock.elapsed(t0 + 62s), 7s);
    clock.pause(t0 + 62s);
    clock.resume(t0 + 72s);
    EXPECT_EQ(clock.elapsed(t0 + 73s), 8s);
}

TEST(RecordingClock, RepeatedPauseKeepsTheFirstInstant) {
    RecordingClock clock;
    const Clock::time_point t0{10s};
    clock.start(t0);
    clock.pause(t0 + 1s);
    clock.pause(t0 + 9s);
    EXPECT_EQ(clock.elapsed(t0 + 20s), 1s);
    clock.resume(t0 + 20s);
    clock.resume(t0 + 30s);
    EXPECT_EQ(clock.elapsed(t0 + 31s), 12s);
}

} // namespace
} // namespace lcs
