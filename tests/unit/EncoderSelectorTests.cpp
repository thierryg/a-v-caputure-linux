// SPDX-License-Identifier: MIT
#include "configuration/Settings.h"
#include "encoding/video/EncoderSelector.h"

#include <gtest/gtest.h>
#include <set>

namespace lcs {
namespace {

EncoderSelector selectorAccepting(std::set<std::string> usable,
                                  std::vector<std::string>* probed = nullptr) {
    return EncoderSelector([usable = std::move(usable), probed](const EncoderCandidate& c,
                                                                const VideoEncodingOptions&,
                                                                Size) -> Status {
        if (probed)
            probed->push_back(c.name);
        if (usable.contains(c.name))
            return {};
        return Error(ErrorCode::EncoderInitFailed, "no " + c.name);
    });
}
constexpr Size kSize{640, 480};

TEST(EncoderSelector, PrefersHardwareThenFallsBack) {
    const VideoEncodingOptions options;
    EXPECT_EQ(
        selectorAccepting({"h264_vaapi", "h264_nvenc", "libx264"}).select(options, kSize)->name,
        "h264_vaapi");
    EXPECT_EQ(selectorAccepting({"h264_nvenc", "libx264"}).select(options, kSize)->technology,
              HardwareMode::Nvenc);
    const auto software = selectorAccepting({"libx264"}).select(options, kSize);
    ASSERT_TRUE(software);
    EXPECT_EQ(software->name, "libx264");
    ASSERT_EQ(software->attempts.size(), 10U) << "nine hardware candidates and libx264";
    EXPECT_EQ(software->attempts[0].reason, "no h264_vaapi") << "every rejection is explained";
    EXPECT_TRUE(software->attempts.back().accepted);
}

TEST(EncoderSelector, SoftwareOnlyNeverTouchesHardware) {
    VideoEncodingOptions options;
    options.hardware = HardwareMode::SoftwareOnly;
    std::vector<std::string> probed;
    EXPECT_EQ(selectorAccepting({"h264_vaapi", "libx264"}, &probed).select(options, kSize)->name,
              "libx264");
    EXPECT_EQ(probed, std::vector<std::string>{"libx264"});
}

TEST(EncoderSelector, ExplicitTechnologyFallsBackToSoftware) {
    VideoEncodingOptions options;
    options.hardware = HardwareMode::QuickSync;
    std::vector<std::string> probed;
    EXPECT_EQ(selectorAccepting({"h264_vaapi", "libx264"}, &probed).select(options, kSize)->name,
              "libx264");
    EXPECT_EQ(probed, (std::vector<std::string>{"h264_qsv", "libx264"}));
}

TEST(EncoderSelector, FullChromaUsesSoftware) {
    VideoEncodingOptions options;
    options.pixelFormat = ChromaSubsampling::Yuv444;
    EXPECT_EQ(selectorAccepting({"h264_vaapi", "libx264"}).select(options, kSize)->name, "libx264");
}

TEST(EncoderSelector, FailureListsEveryAttempt) {
    const auto result = selectorAccepting({}).select({}, kSize);
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code(), ErrorCode::EncoderInitFailed);
    for (const char* name : {"h264_vaapi", "h264_nvenc", "h264_qsv", "libx264", "libopenh264"}) {
        EXPECT_NE(result.error().message().find(name), std::string::npos);
    }
}

TEST(EncoderCandidates, EndWithSoftwareForEveryCodec) {
    for (const auto codec : allValues<VideoCodec>()) {
        const auto candidates = encoderCandidates(codec);
        ASSERT_FALSE(candidates.empty());
        EXPECT_EQ(candidates.back().technology, HardwareMode::SoftwareOnly);
    }
}

TEST(OutputSize, KeepsOrOverridesTheSource) {
    VideoEncodingOptions options;
    EXPECT_EQ(outputSizeFor(options, {1367, 769}), (Size{1366, 768}));
    options.width = 1280;
    options.height = 721;
    EXPECT_EQ(outputSizeFor(options, {1367, 769}), (Size{1280, 720}));
}

} // namespace
} // namespace lcs
