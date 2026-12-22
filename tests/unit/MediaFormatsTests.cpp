// SPDX-License-Identifier: MIT
#include "configuration/Settings.h"
#include "domain/Capture.h"
#include "domain/MediaFormats.h"

#include <gtest/gtest.h>
#include <set>

namespace lcs {
namespace {

template <typename E>
class EnumText : public testing::Test {};
using Enums =
    testing::Types<ImageFormat, Container, VideoCodec, AudioCodec, RateControl, HardwareMode,
                   ChromaSubsampling, TiffCompression, PngStrategy, ColorSpace, ColorRange, Theme,
                   CaptureMode, PostAction, TargetKind, BackendPreference, AudioServer>;
TYPED_TEST_SUITE(EnumText, Enums);

TYPED_TEST(EnumText, RoundTripsAndIsUnique) {
    std::set<std::string_view> names;
    for (const auto value : allValues<TypeParam>()) {
        EXPECT_TRUE(names.insert(toString(value)).second);
        EXPECT_EQ(fromString<TypeParam>(toString(value)), value);
    }
    EXPECT_GE(names.size(), 2U);
    EXPECT_FALSE(fromString<TypeParam>("no-such-value"));
    EXPECT_FALSE(fromString<TypeParam>(""));
}

TEST(ImageFormat, IsDetectedFromThePath) {
    EXPECT_EQ(imageFormatFromPath("/a/b.png"), ImageFormat::Png);
    EXPECT_EQ(imageFormatFromPath("b.JPG"), ImageFormat::Jpeg);
    EXPECT_EQ(imageFormatFromPath("b.jpeg"), ImageFormat::Jpeg);
    EXPECT_EQ(imageFormatFromPath("b.tif"), ImageFormat::Tiff);
    EXPECT_FALSE(imageFormatFromPath("/dir.png/file"));
    EXPECT_FALSE(imageFormatFromPath("png"));
    for (const auto format : allValues<ImageFormat>()) {
        EXPECT_EQ(imageFormatFromPath("x." + std::string(extensionOf(format))), format);
    }
}

TEST(Container, IsDetectedFromThePath) {
    for (const auto container : allValues<Container>()) {
        EXPECT_EQ(containerFromPath("x." + std::string(extensionOf(container))), container);
    }
    EXPECT_FALSE(containerFromPath("x.avi"));
}

TEST(Compatibility, EveryContainerHasAVideoAndAnAudioCodec) {
    for (const auto container : allValues<Container>()) {
        int video = 0;
        int audio = 0;
        for (const auto codec : allValues<VideoCodec>())
            video += isCompatible(container, codec) ? 1 : 0;
        for (const auto codec : allValues<AudioCodec>())
            audio += isCompatible(container, codec) ? 1 : 0;
        EXPECT_GT(video, 0);
        EXPECT_GT(audio, 0);
    }
}

TEST(Compatibility, KnownCombinations) {
    EXPECT_FALSE(isCompatible(Container::WebM, VideoCodec::H264));
    EXPECT_FALSE(isCompatible(Container::WebM, AudioCodec::Aac));
    EXPECT_FALSE(isCompatible(Container::Mp4, VideoCodec::Vp8));
    EXPECT_TRUE(isCompatible(Container::Mkv, AudioCodec::Flac));
    EXPECT_TRUE(isCompatible(Container::Mov, AudioCodec::Pcm));
}

TEST(VideoOptions, DefaultsAreValid) {
    EXPECT_TRUE(VideoEncodingOptions{}.validate());
    EXPECT_TRUE(ImageEncodingOptions{}.validate());
}

TEST(VideoOptions, RejectsImpossibleCombinations) {
    VideoEncodingOptions options;
    options.container = Container::WebM;
    EXPECT_EQ(options.validate().error().code(), ErrorCode::UnsupportedCodec);
    options.videoCodec = VideoCodec::Vp9;
    EXPECT_EQ(options.validate().error().code(), ErrorCode::UnsupportedCodec)
        << "AAC does not fit WebM";
    options.audioCodec = AudioCodec::Opus;
    EXPECT_TRUE(options.validate());
    options.audioSampleRate = 44100;
    EXPECT_EQ(options.validate().error().code(), ErrorCode::InvalidArgument);
}

TEST(VideoOptions, RejectsOutOfRangeNumbers) {
    const auto invalid = [](auto change) {
        VideoEncodingOptions options;
        change(options);
        const Status status = options.validate();
        return !status && status.error().code() == ErrorCode::InvalidArgument;
    };
    EXPECT_TRUE(invalid([](auto& o) { o.framesPerSecond = 0; }));
    EXPECT_TRUE(invalid([](auto& o) { o.framesPerSecond = 241; }));
    EXPECT_TRUE(invalid([](auto& o) { o.quality = 64; }));
    EXPECT_TRUE(invalid([](auto& o) { o.audioChannels = 3; }));
    EXPECT_TRUE(invalid([](auto& o) { o.threads = -1; }));
    EXPECT_TRUE(invalid([](auto& o) { o.width = 20000; }));
}

TEST(ImageOptions, RejectsOutOfRangeNumbers) {
    ImageEncodingOptions options;
    options.jpegQuality = 0;
    EXPECT_FALSE(options.validate());
    options = {};
    options.pngCompression = 10;
    EXPECT_FALSE(options.validate());
}

TEST(VideoOptions, GopDefaultsToTwoSeconds) {
    VideoEncodingOptions options;
    options.framesPerSecond = 25;
    EXPECT_EQ(options.effectiveGop(), 50);
    options.gopSize = 10;
    EXPECT_EQ(options.effectiveGop(), 10);
}

TEST(CapabilityMatrix, StartsUnknownAndRemembersReasons) {
    CapabilityMatrix matrix;
    EXPECT_FALSE(matrix.supports(Feature::ImageDesktop));
    EXPECT_EQ(matrix.of(Feature::ImageDesktop).limitation, Limitation::NotProbed);
    matrix.allow(Feature::ImageDesktop);
    matrix.deny(Feature::WindowList, Limitation::WaylandSecurityModel);
    EXPECT_TRUE(matrix.supports(Feature::ImageDesktop));
    EXPECT_EQ(matrix.of(Feature::WindowList).limitation, Limitation::WaylandSecurityModel);
}

TEST(Feature, TargetsMapToDistinctFeatures) {
    std::set<Feature> features;
    for (const auto kind : allValues<TargetKind>()) {
        features.insert(imageFeature(kind));
        features.insert(videoFeature(kind));
    }
    EXPECT_EQ(features.size(), 10U);
    std::set<std::string_view> names;
    for (std::size_t i = 0; i < kFeatureCount; ++i)
        names.insert(toString(static_cast<Feature>(i)));
    EXPECT_EQ(names.size(), kFeatureCount);
}

} // namespace
} // namespace lcs
