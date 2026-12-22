// SPDX-License-Identifier: MIT
/// Writes real files with FFmpeg and verifies them with the ffprobe and ffmpeg programs.
#include "TestSupport.h"
#include "encoding/video/EncoderSelector.h"

#include <array>
#include <cmath>
#include <cstdio>
#include <map>
#include <numbers>

namespace lcs {
namespace {

using namespace test;

std::string run(const std::string& command) {
    std::string output;
    if (FILE* pipe = ::popen((command + " 2>/dev/null").c_str(), "r")) {
        std::array<char, 65536> buffer{};
        while (const std::size_t n = std::fread(buffer.data(), 1, buffer.size(), pipe))
            output.append(buffer.data(), n);
        ::pclose(pipe);
    }
    return output;
}
std::string probe(const std::filesystem::path& file, const std::string& stream,
                  const std::string& entry) {
    std::string text = run("ffprobe -v error -select_streams " + stream + " -show_entries " +
                           entry + " -of csv=p=0 '" + file.string() + "'");
    text.erase(std::find(text.begin(), text.end(), '\n'), text.end());
    while (!text.empty() && text.back() == ',')
        text.pop_back();
    return text;
}
/// Decodes frame \p index to RGBA.
Image frameOf(const std::filesystem::path& file, int index, Size size) {
    const std::string raw = run(
        "ffmpeg -v error -i '" + file.string() + "' -vf \"select=eq(n\\," + std::to_string(index) +
        "),scale=in_range=limited\" -frames:v 1 -f rawvideo -pix_fmt rgba -");
    if (raw.size() !=
        static_cast<std::size_t>(size.width) * static_cast<std::size_t>(size.height) * 4)
        return {};
    return Image::fromView({reinterpret_cast<const std::uint8_t*>(raw.data()),
                            size,
                            static_cast<std::size_t>(size.width) * 4,
                            PixelFormat::RGBA,
                            {}});
}

constexpr Size kSize{322, 242}; // Not a multiple of 16, like most windows.
constexpr int kFps = 25;
constexpr Rgba kFirst{200, 40, 40};
constexpr Rgba kSecond{40, 60, 200};

/// One second in kFirst, one second in kSecond, with a 440 Hz tone.
Result<EncoderSelection> writeClip(const std::filesystem::path& file,
                                   const VideoEncodingOptions& options, bool audio) {
    const auto writer = createFfmpegMediaWriter();
    auto selection = writer->open({file, options, kSize, audio});
    if (!selection)
        return selection;
    std::vector<float> tone(
        static_cast<std::size_t>(options.audioSampleRate / kFps * options.audioChannels));
    std::int64_t sample = 0;
    for (int i = 0; i < 2 * kFps; ++i) {
        const Image frame = solid(kSize, i < kFps ? kFirst : kSecond, PixelFormat::BGRx);
        const FrameView view = frame.view();
        const bool repeated = i % 5 == 3; // Exercises the unchanged-frame path.
        if (const Status s = writer->writeVideo(repeated ? nullptr : &view, i); !s)
            return s.error();
        if (audio) {
            for (std::size_t j = 0; j < tone.size(); ++j) {
                tone[j] = 0.5F * std::sin(static_cast<float>(sample) * 440.0F * 2.0F *
                                          std::numbers::pi_v<float> /
                                          static_cast<float>(options.audioSampleRate));
                sample += (j + 1) % static_cast<std::size_t>(options.audioChannels) == 0 ? 1 : 0;
            }
            if (const Status s = writer->writeAudio(tone); !s)
                return s.error();
        }
    }
    if (const Status s = writer->finish(); !s)
        return s.error();
    return selection;
}

struct Combination {
    Container container;
    VideoCodec video;
    AudioCodec audio;
};
std::vector<Combination> combinations() {
    std::vector<Combination> all;
    for (const auto c : allValues<Container>())
        for (const auto v : allValues<VideoCodec>())
            if (isCompatible(c, v))
                for (const auto a : allValues<AudioCodec>())
                    if (isCompatible(c, a))
                        all.push_back({c, v, a});
    return all;
}

class EveryCombination : public testing::TestWithParam<Combination> {};
TEST_P(EveryCombination, IsPlayable) {
    const TempDir dir;
    VideoEncodingOptions options;
    options.container = GetParam().container;
    options.videoCodec = GetParam().video;
    options.audioCodec = GetParam().audio;
    options.framesPerSecond = kFps;
    options.hardware = HardwareMode::SoftwareOnly;
    options.preset = "ultrafast";
    const auto file = dir / ("clip." + std::string(extensionOf(options.container)));
    const auto result = writeClip(file, options, true);
    if (!result && result.error().code() == ErrorCode::EncoderInitFailed) {
        GTEST_SKIP() << "this FFmpeg build has no encoder: " << result.error().message();
    }
    ASSERT_TRUE(result) << result.error().describe();
    EXPECT_EQ(probe(file, "v:0", "stream=width,height"), "322,242");
    const std::map<VideoCodec, std::string> video{{VideoCodec::H264, "h264"},
                                                  {VideoCodec::Hevc, "hevc"},
                                                  {VideoCodec::Av1, "av1"},
                                                  {VideoCodec::Vp9, "vp9"},
                                                  {VideoCodec::Vp8, "vp8"}};
    EXPECT_EQ(probe(file, "v:0", "stream=codec_name"), video.at(options.videoCodec));
    const std::map<AudioCodec, std::string> audio{{AudioCodec::Aac, "aac"},
                                                  {AudioCodec::Opus, "opus"},
                                                  {AudioCodec::Flac, "flac"},
                                                  {AudioCodec::Pcm, "pcm_s16le"}};
    EXPECT_EQ(probe(file, "a:0", "stream=codec_name"), audio.at(options.audioCodec));
    EXPECT_NEAR(std::stod(probe(file, "v:0", "format=duration")), 2.0, 0.08);
    if (options.videoCodec != VideoCodec::Vp8) { // VP8 is BT.601 by definition.
        EXPECT_EQ(probe(file, "v:0", "stream=color_space"), "bt709");
    }
    const auto expectColor = [&](int index, Rgba expected) {
        const Image frame = frameOf(file, index, kSize);
        ASSERT_FALSE(frame.empty()) << "frame " << index << " is not decodable";
        const Rgba actual = pixelAt(frame.view(), 160, 120);
        EXPECT_NEAR(actual.r, expected.r, 16);
        EXPECT_NEAR(actual.g, expected.g, 16);
        EXPECT_NEAR(actual.b, expected.b, 16);
    };
    expectColor(5, kFirst);
    expectColor(45, kSecond);
}
INSTANTIATE_TEST_SUITE_P(Codecs, EveryCombination, testing::ValuesIn(combinations()),
                         [](const auto& tested) {
                             return std::string(toString(tested.param.container)) + "_" +
                                    std::string(toString(tested.param.video)) + "_" +
                                    std::string(toString(tested.param.audio));
                         });

/// Some distributions, such as Enterprise Linux 10, ship FFmpeg without a usable H.264 encoder.
bool hasH264() {
    return EncoderSelector(ffmpegEncoderProbe()).select({}, kSize).ok();
}

TEST(MediaWriter, AutomaticSelectionProducesAValidFile) {
    if (!hasH264())
        GTEST_SKIP() << "this FFmpeg build has no usable H.264 encoder";
    const TempDir dir;
    VideoEncodingOptions options;
    options.framesPerSecond = kFps;
    const auto result = writeClip(dir / "clip.mp4", options, true);
    ASSERT_TRUE(result) << result.error().describe();
    RecordProperty("encoder", result->name);
    std::printf("selected encoder: %s\n", result->name.c_str());
    EXPECT_EQ(probe(dir / "clip.mp4", "v:0", "stream=codec_name"), "h264");
    EXPECT_NEAR(pixelAt(frameOf(dir / "clip.mp4", 45, kSize).view(), 160, 120).b, kSecond.b, 16);
}

TEST(MediaWriter, ScalesAndSupportsRateControlAndChroma) {
    if (!hasH264())
        GTEST_SKIP() << "this FFmpeg build has no usable H.264 encoder";
    for (const auto control : allValues<RateControl>()) {
        for (const auto chroma : allValues<ChromaSubsampling>()) {
            const TempDir dir;
            VideoEncodingOptions options;
            options.framesPerSecond = kFps;
            options.hardware = HardwareMode::SoftwareOnly;
            options.rateControl = control;
            options.pixelFormat = chroma;
            options.width = 160;
            options.height = 120;
            const auto result = writeClip(dir / "clip.mp4", options, false);
            if (!result && chroma != ChromaSubsampling::Yuv420 &&
                result.error().code() == ErrorCode::EncoderInitFailed) {
                continue; // OpenH264, the encoder of Fedora, knows 4:2:0 only.
            }
            ASSERT_TRUE(result) << toString(control) << " " << toString(chroma) << ": "
                                << result.error().describe();
            EXPECT_EQ(probe(dir / "clip.mp4", "v:0", "stream=width,height"), "160,120");
            EXPECT_EQ(probe(dir / "clip.mp4", "v:0", "stream=pix_fmt"),
                      "yuv" + std::string(toString(chroma)).substr(3) + "p");
        }
    }
}

TEST(MediaWriter, FastStartPutsTheIndexFirst) {
    if (!hasH264())
        GTEST_SKIP() << "this FFmpeg build has no usable H.264 encoder";
    for (const bool fast : {true, false}) {
        const TempDir dir;
        VideoEncodingOptions options;
        options.framesPerSecond = kFps;
        options.hardware = HardwareMode::SoftwareOnly;
        options.fastStart = fast;
        ASSERT_TRUE(writeClip(dir / "clip.mp4", options, false));
        const std::string data = readFile(dir / "clip.mp4");
        EXPECT_EQ(data.find("moov") < data.find("mdat"), fast);
    }
}

TEST(MediaWriter, AdaptsToAChangedFrameSize) {
    if (!hasH264())
        GTEST_SKIP() << "this FFmpeg build has no usable H.264 encoder";
    const TempDir dir;
    VideoEncodingOptions options;
    options.framesPerSecond = kFps;
    options.hardware = HardwareMode::SoftwareOnly;
    const auto writer = createFfmpegMediaWriter();
    ASSERT_TRUE(writer->open({dir / "clip.mkv", options, {320, 240}, false}));
    for (int i = 0; i < 20; ++i) {
        const Image frame = solid(i < 10 ? Size{320, 240} : Size{401, 199}, kFirst);
        const FrameView view = frame.view();
        ASSERT_TRUE(writer->writeVideo(&view, i));
    }
    ASSERT_TRUE(writer->finish());
    EXPECT_EQ(probe(dir / "clip.mkv", "v:0", "stream=width,height"), "320,240");
}

TEST(MediaWriter, ReportsAnUnwritablePath) {
    VideoEncodingOptions options;
    options.hardware = HardwareMode::SoftwareOnly;
    EXPECT_FALSE(
        createFfmpegMediaWriter()->open({"/nonexistent-lcs/clip.mp4", options, kSize, false}));
}

TEST(EncoderProbe, MatchesReality) {
    // Whatever the probe accepts must really encode.
    for (const auto codec : {VideoCodec::H264, VideoCodec::Hevc}) {
        for (const auto& candidate : encoderCandidates(codec)) {
            VideoEncodingOptions options;
            options.videoCodec = codec;
            options.framesPerSecond = kFps;
            options.hardware = candidate.technology;
            if (candidate.technology == HardwareMode::SoftwareOnly ||
                !ffmpegEncoderProbe()(candidate, options, kSize))
                continue;
            const TempDir dir;
            const auto result = writeClip(dir / "clip.mkv", options, false);
            ASSERT_TRUE(result) << candidate.name << ": " << result.error().describe();
            EXPECT_EQ(result->name, candidate.name);
            EXPECT_NEAR(pixelAt(frameOf(dir / "clip.mkv", 45, kSize).view(), 160, 120).b, kSecond.b,
                        16)
                << candidate.name;
        }
    }
}

} // namespace
} // namespace lcs
