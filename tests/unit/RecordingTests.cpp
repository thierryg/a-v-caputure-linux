// SPDX-License-Identifier: MIT
#include "TestSupport.h"
#include "application/FrameMailbox.h"
#include "application/ScreenshotService.h"

#include <future>

namespace lcs {
namespace {

using namespace test;
using namespace std::chrono_literals;

TEST(FrameMailbox, DeliversOnlyTheNewestFrameOnce) {
    FrameMailbox mailbox;
    EXPECT_EQ(mailbox.take(), nullptr);
    mailbox.onFrame(solid({2, 2}, {1, 1, 1}).view());
    mailbox.onFrame(solid({2, 2}, {2, 2, 2}).view());
    const Image* frame = mailbox.take();
    ASSERT_NE(frame, nullptr);
    EXPECT_EQ(pixelAt(frame->view(), 0, 0), (Rgba{2, 2, 2}));
    EXPECT_EQ(mailbox.take(), nullptr);
    EXPECT_FALSE(mailbox.endReason());
    mailbox.onStreamEnded(Error(ErrorCode::SourceLost, "closed"));
    EXPECT_EQ(mailbox.endReason()->code(), ErrorCode::SourceLost);
}

TEST(FrameMailbox, SurvivesConcurrentUse) {
    FrameMailbox mailbox;
    std::jthread producer([&mailbox](const std::stop_token& stop) {
        for (int i = 0; !stop.stop_requested(); i = (i + 1) % 256)
            mailbox.onFrame(solid({16, 16}, {i, i, i}).view());
    });
    for (int taken = 0; taken < 200;) {
        if (const Image* frame = mailbox.take()) {
            EXPECT_EQ(pixelAt(frame->view(), 0, 0), pixelAt(frame->view(), 15, 15)) << "torn frame";
            ++taken;
        }
    }
}

TEST(CroppingSink, ClipsToTheFrame) {
    FrameMailbox mailbox;
    CroppingSink sink(mailbox, {6, 6, 100, 100});
    const Image image = gradient({8, 8});
    sink.onFrame(image.view());
    const Image* frame = mailbox.take();
    ASSERT_NE(frame, nullptr);
    EXPECT_EQ(frame->size(), (Size{2, 2}));
    EXPECT_EQ(pixelAt(frame->view(), 0, 0), pixelAt(image.view(), 6, 6));
    CroppingSink outside(mailbox, {50, 50, 5, 5});
    outside.onFrame(image.view());
    EXPECT_EQ(mailbox.take(), nullptr);
}

struct SessionFixture : testing::Test {
    TempDir dir;
    std::shared_ptr<FakeVideoCapture::Control> video =
        std::make_shared<FakeVideoCapture::Control>();
    std::shared_ptr<FakeWriter::Control> writer = std::make_shared<FakeWriter::Control>();
    FakeAudioBackend audio;
    RecordingConfig config;
    std::vector<RecordingState> states;
    std::mutex statesMutex;
    std::unique_ptr<RecordingSession> session;
    std::future<Result<RecordingSummary>> outcome;

    SessionFixture() {
        config.output.directory = dir.path();
        config.output.filenamePattern = "video";
        config.output.minimumFreeBytes = 0;
        config.encoding.framesPerSecond = 50;
    }
    void withAudio() {
        config.audio.push_back({{AudioSourceKind::Microphone, "mic", "Mic", 0}, 1.0F});
    }
    void start() {
        session = std::make_unique<RecordingSession>(
            config,
            RecordingDependencies{std::make_unique<FakeVideoCapture>(video), &audio,
                                  std::make_unique<FakeWriter>(writer)},
            [this](RecordingState s) {
                const std::lock_guard lock(statesMutex);
                states.push_back(s);
            });
        outcome = std::async(std::launch::async, [this] { return session->run(); });
    }
    bool framesReach(std::size_t n) {
        return eventually([this, n] { return writer->frames() >= n; });
    }
};

TEST_F(SessionFixture, RecordsAndPublishes) {
    start();
    ASSERT_TRUE(framesReach(5));
    EXPECT_FALSE(std::filesystem::exists(dir / "video.mp4")) << "published only when complete";
    session->stop();
    const auto summary = outcome.get();
    ASSERT_TRUE(summary) << summary.error().describe();
    EXPECT_EQ(summary->path, dir / "video.mp4");
    EXPECT_FALSE(summary->interruption);
    EXPECT_EQ(readFile(dir / "video.mp4"), "video");
    EXPECT_EQ(dir.fileCount(), 1U);
    EXPECT_TRUE(writer->finished);
    EXPECT_TRUE(video->stopped);
    EXPECT_EQ(states, (std::vector{RecordingState::Starting, RecordingState::Recording,
                                   RecordingState::Stopping, RecordingState::Idle}));
    EXPECT_GE(writer->repeated, 4U) << "an unchanged screen repeats the frame";
}

TEST_F(SessionFixture, IndicesIncreaseWithTheClock) {
    start();
    ASSERT_TRUE(framesReach(20));
    session->stop();
    const auto summary = outcome.get();
    ASSERT_TRUE(summary);
    const auto& indices = writer->indices;
    EXPECT_EQ(indices.front(), 0);
    EXPECT_TRUE(std::is_sorted(indices.begin(), indices.end(), std::less_equal<>()))
        << "strictly increasing";
    EXPECT_NEAR(static_cast<double>(indices.back() + 1) * 20.0,
                static_cast<double>(summary->duration.count()), 60.0);
}

TEST_F(SessionFixture, CountsFramesSkippedByASlowEncoder) {
    writer->encodeTime = 50ms; // 2.5 times the frame interval.
    start();
    ASSERT_TRUE(framesReach(6));
    session->stop();
    const auto summary = outcome.get();
    ASSERT_TRUE(summary);
    EXPECT_GT(summary->droppedFrames, 3U);
    EXPECT_EQ(static_cast<std::uint64_t>(writer->indices.back()) + 1,
              summary->encodedFrames + summary->droppedFrames);
}

TEST_F(SessionFixture, PauseStopsTheClock) {
    start();
    ASSERT_TRUE(framesReach(3));
    session->pause();
    ASSERT_TRUE(eventually([this] { return session->status().state == RecordingState::Paused; }));
    std::this_thread::sleep_for(50ms); // A frame in progress may still finish.
    const auto frames = writer->frames();
    const auto duration = session->status().duration;
    std::this_thread::sleep_for(200ms);
    EXPECT_EQ(writer->frames(), frames);
    EXPECT_EQ(session->status().duration, duration);
    session->resume();
    ASSERT_TRUE(framesReach(frames + 5));
    session->stop();
    const auto summary = outcome.get();
    ASSERT_TRUE(summary);
    for (std::size_t i = 1; i < writer->indices.size(); ++i) {
        EXPECT_LE(writer->indices[i] - writer->indices[i - 1], 5) << "the pause must leave no gap";
    }
}

TEST_F(SessionFixture, StopWorksWhilePaused) {
    start();
    ASSERT_TRUE(framesReach(1));
    session->pause();
    session->stop();
    EXPECT_TRUE(outcome.get());
}

TEST_F(SessionFixture, AudioTrackMatchesTheDuration) {
    withAudio();
    start();
    ASSERT_TRUE(framesReach(25));
    EXPECT_TRUE(eventually([this] { return session->status().audioPeak > 0.2F; }));
    session->stop();
    const auto summary = outcome.get();
    ASSERT_TRUE(summary);
    const double seconds = static_cast<double>(writer->audio.size()) / 2.0 / 48000.0;
    EXPECT_NEAR(seconds, static_cast<double>(summary->duration.count()) / 1000.0, 0.002);
    const auto loud =
        std::count_if(writer->audio.begin(), writer->audio.end(), [](float s) { return s > 0.2F; });
    EXPECT_GT(static_cast<double>(loud) / static_cast<double>(writer->audio.size()), 0.5);
}

TEST_F(SessionFixture, SurvivesALostMicrophone) {
    withAudio();
    start();
    ASSERT_TRUE(framesReach(3));
    audio.loseSource = true;
    ASSERT_TRUE(eventually([this] { return !session->status().lostAudioSources.empty(); }));
    EXPECT_EQ(session->status().state, RecordingState::Recording);
    session->stop();
    const auto summary = outcome.get();
    ASSERT_TRUE(summary);
    EXPECT_FALSE(summary->interruption);
}

TEST_F(SessionFixture, SavesWhatExistsWhenTheSourceVanishes) {
    start();
    ASSERT_TRUE(framesReach(3));
    video->sink.load()->onStreamEnded(Error(ErrorCode::SourceLost, "window closed"));
    const auto summary = outcome.get();
    ASSERT_TRUE(summary);
    ASSERT_TRUE(summary->interruption);
    EXPECT_EQ(summary->interruption->code(), ErrorCode::SourceLost);
    EXPECT_TRUE(std::filesystem::exists(summary->path));
}

TEST_F(SessionFixture, SavesWhatExistsWhenEncodingFails) {
    writer->videoError = Error(ErrorCode::EncodingFailed, "gpu reset");
    writer->failAfter = 3;
    start();
    const auto summary = outcome.get();
    ASSERT_TRUE(summary);
    EXPECT_EQ(summary->interruption->code(), ErrorCode::EncodingFailed);
    EXPECT_EQ(summary->encodedFrames, 3U);
}

TEST_F(SessionFixture, AudioWriteFailureEndsTheRecording) {
    withAudio();
    writer->audioError = Error(ErrorCode::EncodingFailed, "audio muxing");
    start();
    const auto summary = outcome.get();
    ASSERT_TRUE(summary);
    EXPECT_EQ(summary->interruption->message(), "audio muxing");
}

TEST_F(SessionFixture, FailuresLeaveNoFile) {
    writer->videoError = Error(ErrorCode::EncodingFailed, "first frame");
    start();
    EXPECT_FALSE(outcome.get());
    EXPECT_EQ(dir.fileCount(), 0U);
    EXPECT_EQ(states.back(), RecordingState::Idle);
}

TEST_F(SessionFixture, PropagatesStartupErrors) {
    video->startError = Error(ErrorCode::PermissionDenied, "refused");
    start();
    EXPECT_EQ(outcome.get().error().code(), ErrorCode::PermissionDenied);
    video->startError.reset();
    writer->openError = Error(ErrorCode::EncoderInitFailed, "none");
    start();
    EXPECT_EQ(outcome.get().error().code(), ErrorCode::EncoderInitFailed);
    writer->openError.reset();
    withAudio();
    audio.startError = Error(ErrorCode::AudioUnavailable, "busy");
    start();
    EXPECT_EQ(outcome.get().error().code(), ErrorCode::AudioUnavailable);
    EXPECT_EQ(dir.fileCount(), 0U);
}

TEST_F(SessionFixture, RejectsInvalidOptionsBeforeCapturing) {
    config.encoding.container = Container::WebM; // With H.264.
    start();
    EXPECT_EQ(outcome.get().error().code(), ErrorCode::UnsupportedCodec);
    EXPECT_EQ(video->sink.load(), nullptr) << "the screen must not be captured";
}

TEST_F(SessionFixture, StopsAtTheDurationLimit) {
    config.maximumDuration = 1s;
    start();
    const auto summary = outcome.get();
    ASSERT_TRUE(summary);
    EXPECT_NEAR(static_cast<double>(summary->duration.count()), 1000.0, 60.0);
    EXPECT_FALSE(summary->interruption);
}

TEST_F(SessionFixture, StopsAtTheSizeLimit) {
    config.maximumBytes = 1000;
    start();
    const auto summary = outcome.get();
    ASSERT_TRUE(summary);
    EXPECT_EQ(summary->encodedFrames, 10U);
}

TEST_F(SessionFixture, RunsOnlyOnce) {
    start();
    ASSERT_TRUE(framesReach(1));
    EXPECT_EQ(session->run().error().code(), ErrorCode::InvalidState);
    session->stop();
    EXPECT_TRUE(outcome.get());
}

TEST_F(SessionFixture, StopBeforeStartCancels) {
    session = std::make_unique<RecordingSession>(
        config, RecordingDependencies{std::make_unique<FakeVideoCapture>(video), &audio,
                                      std::make_unique<FakeWriter>(writer)});
    session->stop();
    EXPECT_EQ(session->run().error().code(), ErrorCode::Cancelled);
    EXPECT_EQ(dir.fileCount(), 0U);
}

class ScriptedGrabber final : public IFrameGrabber {
public:
    explicit ScriptedGrabber(std::vector<Result<bool>> script) : script_(std::move(script)) {}
    Result<std::optional<FrameView>> grab() override {
        const auto step = next_ < script_.size() ? script_[next_++] : Result<bool>(false);
        if (!step)
            return step.error();
        return *step ? std::optional(image_.view()) : std::optional<FrameView>();
    }

private:
    std::vector<Result<bool>> script_;
    std::size_t next_ = 0;
    Image image_ = solid({4, 4}, {1, 2, 3});
};

class CountingSink final : public IFrameSink {
public:
    void onFrame(const FrameView&) override { ++frames; }
    void onStreamEnded(const Error& e) override {
        code = e.code();
        ended = true;
    }
    std::atomic<int> frames{0};
    std::atomic<ErrorCode> code{ErrorCode::Internal};
    std::atomic<bool> ended{false};
};

PacedVideoCapture paced(std::vector<Result<bool>> script) {
    return PacedVideoCapture([script = std::move(script)](const VideoCaptureRequest&) {
        return Result<std::unique_ptr<IFrameGrabber>>(std::make_unique<ScriptedGrabber>(script));
    });
}
VideoCaptureRequest fast() {
    VideoCaptureRequest request;
    request.framesPerSecond = 200;
    return request;
}

TEST(PacedCapture, ForwardsChangesAndIgnoresUnchangedFrames) {
    CountingSink sink;
    auto capture = paced({true, false, true, false, false, true});
    const auto info = capture.start(fast(), sink, {});
    ASSERT_TRUE(info);
    EXPECT_EQ(info->size, (Size{4, 4}));
    EXPECT_TRUE(eventually([&] { return sink.frames == 3; }));
    capture.stop();
    EXPECT_EQ(sink.frames, 3);
    EXPECT_FALSE(sink.ended);
}

TEST(PacedCapture, ToleratesAHiddenWindow) {
    CountingSink sink;
    auto capture = paced({true, Error(ErrorCode::SourceHidden, "minimized"), true});
    ASSERT_TRUE(capture.start(fast(), sink, {}));
    EXPECT_TRUE(eventually([&] { return sink.frames == 2; }));
    EXPECT_FALSE(sink.ended);
}

TEST(PacedCapture, ReportsALostSource) {
    CountingSink sink;
    auto capture = paced({true, Error(ErrorCode::Internal, "bad window")});
    ASSERT_TRUE(capture.start(fast(), sink, {}));
    EXPECT_TRUE(eventually([&] { return sink.ended.load(); }));
    EXPECT_EQ(sink.code, ErrorCode::SourceLost);
}

TEST(PacedCapture, FailsWhenNoFirstFrameExists) {
    CountingSink sink;
    EXPECT_FALSE(paced({Error(ErrorCode::SourceHidden, "minimized")}).start(fast(), sink, {}));
    VideoCaptureRequest invalid;
    invalid.framesPerSecond = 0;
    EXPECT_EQ(paced({true}).start(invalid, sink, {}).error().code(), ErrorCode::InvalidArgument);
}

TEST(ScreenshotSave, WritesTheRequestedFormat) {
    const TempDir dir;
    ImageEncodingOptions options;
    options.format = ImageFormat::Bmp;
    const auto path =
        ScreenshotService::save(gradient({5, 5}), options, {dir.path(), "shot", 0, {}, false}, {});
    ASSERT_TRUE(path) << path.error().describe();
    EXPECT_EQ(*path, dir / "shot.bmp");
    EXPECT_EQ(readFile(*path).substr(0, 2), "BM");
    EXPECT_EQ(dir.fileCount(), 1U);
}

} // namespace
} // namespace lcs
