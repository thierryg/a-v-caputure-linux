// SPDX-License-Identifier: MIT
#include "audio/AudioMixer.h"

#include <algorithm>
#include <gtest/gtest.h>

namespace lcs {
namespace {

using namespace std::chrono_literals;

/// 1000 Hz mono makes one frame equal to one millisecond.
struct MixerFixture : testing::Test {
    std::int64_t now = 0;
    AudioMixer mixer{{1000, 1}, 100ms, [this] { return now; }};
    /// Delivers \p count frames that were captured just before now.
    void deliver(IAudioSink& sink, std::size_t count, float value) {
        now += static_cast<std::int64_t>(count);
        sink.onSamples(std::vector<float>(count, value));
    }
};

TEST_F(MixerFixture, IsSilentWithoutInput) {
    const auto out = mixer.mix(5);
    EXPECT_EQ(out, std::vector<float>(5, 0.0F));
    EXPECT_EQ(mixer.peak(), 0.0F);
}

TEST_F(MixerFixture, SumsInputsWithGain) {
    auto& a = mixer.addInput("a", 1.0F);
    auto& b = mixer.addInput("b", 0.5F);
    mixer.setActive(true);
    now = 10;
    a.onSamples(std::vector<float>(10, 0.25F));
    b.onSamples(std::vector<float>(10, 0.5F));
    for (const float sample : mixer.mix(10))
        EXPECT_FLOAT_EQ(sample, 0.5F);
    EXPECT_FLOAT_EQ(mixer.peak(), 0.5F);
}

TEST_F(MixerFixture, ClampsInsteadOfWrapping) {
    auto& a = mixer.addInput("a", 4.0F);
    mixer.setActive(true);
    deliver(a, 4, -0.9F);
    EXPECT_EQ(mixer.mix(4), std::vector<float>(4, -1.0F));
}

TEST_F(MixerFixture, IgnoresSamplesWhileInactive) {
    auto& a = mixer.addInput("a", 1.0F);
    deliver(a, 5, 1.0F);
    EXPECT_EQ(mixer.mix(5), std::vector<float>(5, 0.0F));
}

TEST_F(MixerFixture, PadsALateSource) {
    auto& a = mixer.addInput("a", 1.0F);
    mixer.setActive(true);
    now = 20; // The source starts 20 ms into the recording.
    deliver(a, 5, 1.0F);
    const auto out = mixer.mix(25);
    EXPECT_EQ(std::count(out.begin(), out.begin() + 20, 0.0F), 20);
    EXPECT_EQ(std::count(out.begin() + 20, out.end(), 1.0F), 5);
}

TEST_F(MixerFixture, TrimsSamplesCapturedBeforeTheStart) {
    auto& a = mixer.addInput("a", 1.0F);
    mixer.setActive(true);
    now = 3; // Ten frames arrive, seven of which predate the recording.
    a.onSamples(std::vector<float>{0, 0, 0, 0, 0, 0, 0, 1, 1, 1});
    EXPECT_EQ(mixer.mix(4), (std::vector<float>{1, 1, 1, 0}));
}

TEST_F(MixerFixture, OffsetDelaysTheAudio) {
    auto& a = mixer.addInput("a", 1.0F);
    mixer.setOffset(10ms);
    mixer.setActive(true);
    deliver(a, 5, 1.0F);
    const auto out = mixer.mix(15);
    EXPECT_EQ(out[9], 0.0F);
    EXPECT_EQ(out[10], 1.0F);
}

TEST_F(MixerFixture, BacklogIsBounded) {
    auto& a = mixer.addInput("a", 1.0F);
    mixer.setActive(true);
    for (int i = 0; i < 50; ++i)
        deliver(a, 10, 1.0F);
    EXPECT_GT(mixer.droppedFrames(), 0U);
    const auto out = mixer.mix(500);
    EXPECT_LE(std::count(out.begin(), out.end(), 1.0F), 100);
}

TEST_F(MixerFixture, ReportsALostSourceOnce) {
    auto& a = mixer.addInput("Microphone", 1.0F);
    a.onSourceLost(Error(ErrorCode::AudioDeviceLost, "gone"));
    EXPECT_EQ(mixer.takeLostSources(), std::vector<std::string>{"Microphone"});
    EXPECT_TRUE(mixer.takeLostSources().empty());
}

TEST(AudioMixer, KeepsChannelsInterleaved) {
    std::int64_t now = 2;
    AudioMixer mixer({1000, 2}, 100ms, [&now] { return now; });
    auto& a = mixer.addInput("a", 1.0F);
    mixer.setActive(true);
    a.onSamples(std::vector<float>{0.1F, 0.2F, 0.3F, 0.4F});
    EXPECT_EQ(mixer.mix(2), (std::vector<float>{0.1F, 0.2F, 0.3F, 0.4F}));
}

} // namespace
} // namespace lcs
