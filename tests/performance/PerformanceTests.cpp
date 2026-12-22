// SPDX-License-Identifier: MIT
/// Measures the hot paths and fails only on limits that a slow CI machine still meets.
/// The printed figures are the interesting part.
#include "TestSupport.h"
#include "application/FrameMailbox.h"
#include "audio/AudioMixer.h"
#include "encoding/image/ImageEncoder.h"
#include "encoding/video/MediaWriter.h"

#include <algorithm>
#include <ctime>
#include <sys/resource.h>

namespace lcs {
namespace {

using namespace test;
constexpr Size kFullHd{1920, 1080};
constexpr double kFrameBudgetMs = 1000.0 / 30;

/// Median duration in milliseconds.
template <typename Operation>
double medianMs(int repetitions, Operation operation) {
    std::vector<double> times;
    for (int i = 0; i < repetitions; ++i) {
        const auto start = Clock::now();
        operation();
        times.push_back(std::chrono::duration<double, std::milli>(Clock::now() - start).count());
    }
    std::nth_element(times.begin(), times.begin() + repetitions / 2, times.end());
    return times[static_cast<std::size_t>(repetitions / 2)];
}
double cpuSeconds() {
    timespec t{};
    clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &t);
    return static_cast<double>(t.tv_sec) + static_cast<double>(t.tv_nsec) / 1e9;
}
void report(const std::string& what, double value, const char* unit) {
    std::printf("PERF %-40s %9.3f %s\n", what.c_str(), value, unit);
}
/// Colored areas with text-like detail that moves: closer to a desktop than noise or a flat color.
Image desktopLike(int step) {
    Image image = gradient(kFullHd, PixelFormat::BGRx);
    for (int line = 0; line < 40; ++line) {
        for (int x = 0; x < 900; ++x) {
            if ((x * 7 + line * 13) % 5 < 2) {
                for (int y = 0; y < 8; ++y)
                    setPixel(image, 100 + (x + step * 4) % 1700, 60 + line * 24 + y, {20, 20, 20});
            }
        }
    }
    return image;
}

TEST(Performance, FrameHandOff) {
    const Image frame = desktopLike(0);
    FrameMailbox mailbox;
    const double ms = medianMs(100, [&] {
        mailbox.onFrame(frame.view());
        ASSERT_NE(mailbox.take(), nullptr);
    });
    report("frame hand-off 1920x1080", ms, "ms");
    EXPECT_LT(ms, kFrameBudgetMs);
}

TEST(Performance, ColorConversion) {
    const Image frame = desktopLike(0);
    const double ms = medianMs(30, [&] {
        Image copy = frame.clone();
        copy.convertToRgba();
    });
    report("BGRx to RGBA 1920x1080", ms, "ms");
    EXPECT_LT(ms, 100);
}

TEST(Performance, ImageFormats) {
    const Image frame = desktopLike(0);
    for (const ImageFormat format : availableImageFormats()) {
        ImageEncodingOptions options;
        options.format = format;
        std::size_t bytes = 0;
        const double ms = medianMs(3, [&] {
            const auto encoded = encodeImage(frame, options);
            ASSERT_TRUE(encoded);
            bytes = encoded->size();
        });
        report(std::string(toString(format)) + " 1920x1080", ms,
               ("ms, " + std::to_string(bytes / 1024) + " KiB").c_str());
        EXPECT_LT(ms, 10000);
    }
}

TEST(Performance, AudioMixing) {
    std::atomic<std::int64_t> position{0};
    AudioMixer mixer({48000, 2}, std::chrono::milliseconds(500), [&] { return position.load(); });
    std::vector<IAudioSink*> inputs;
    for (int i = 0; i < 4; ++i)
        inputs.push_back(&mixer.addInput("input", 0.5F));
    mixer.setActive(true);
    const std::vector<float> block(960, 0.1F);
    const auto start = Clock::now();
    for (int i = 0; i < 1000; ++i) { // 10 s of sound.
        for (IAudioSink* input : inputs)
            input->onSamples(block);
        position += 480;
        ASSERT_EQ(mixer.mix(480).size(), 960U);
    }
    const double seconds = std::chrono::duration<double>(Clock::now() - start).count();
    report("audio mixing, 4 sources", 10 / seconds, "x real time");
    EXPECT_GT(10 / seconds, 10);
}

TEST(Performance, SoftwareVideoEncoding) {
    constexpr int kFrames = 60;
    std::vector<Image> frames;
    for (int i = 0; i < 15; ++i)
        frames.push_back(desktopLike(i));
    const TempDir dir;
    MediaWriterConfig config;
    config.path = dir / "video.mkv";
    config.options.container = Container::Mkv;
    config.options.hardware = HardwareMode::SoftwareOnly;
    config.options.framesPerSecond = 30;
    config.sourceSize = kFullHd;
    const auto writer = createFfmpegMediaWriter();
    const auto selection = writer->open(config);
    if (!selection)
        GTEST_SKIP() << selection.error().describe();
    const double cpu = cpuSeconds();
    const auto start = Clock::now();
    for (int i = 0; i < kFrames; ++i) {
        const FrameView view = frames[static_cast<std::size_t>(i) % frames.size()].view();
        ASSERT_TRUE(writer->writeVideo(&view, i));
    }
    ASSERT_TRUE(writer->finish());
    const double seconds = std::chrono::duration<double>(Clock::now() - start).count();
    report("encoding with " + selection->name + " 1920x1080", kFrames / seconds, "frames/s");
    report("  CPU time per frame", (cpuSeconds() - cpu) * 1000 / kFrames, "ms");
    rusage usage{};
    getrusage(RUSAGE_SELF, &usage);
    report("  peak resident memory", static_cast<double>(usage.ru_maxrss) / 1024, "MiB");
    EXPECT_GT(kFrames / seconds, 2);
}

} // namespace
} // namespace lcs
