// SPDX-License-Identifier: MIT
#include "application/RecordingSession.h"

#include "application/FrameMailbox.h"
#include "audio/AudioMixer.h"
#include "core/Logger.h"

#include <iterator>
#include <thread>

namespace lcs {
namespace {

using namespace std::chrono_literals;
using std::chrono::duration_cast;

constexpr auto kAudioPeriod = 10ms;
constexpr auto kLimitCheckPeriod = 1s;
constexpr auto kMixerBacklog = 600ms;
constexpr double kFpsSmoothing = 0.1;

} // namespace

/// Owns the audio sources, the mixer, and the thread that feeds the audio encoder.
class RecordingSession::AudioPipeline {
public:
    AudioPipeline(RecordingSession& session, AudioFormat format)
        : session_(session), format_(format),
          // Advancing the audio (negative offset) requires waiting for future samples.
          lag_(session.config_.audioBuffer + std::max(0ms, -session.config_.audioOffset)),
          mixer_(format,
                 kMixerBacklog + session.config_.audioBuffer +
                     std::chrono::abs(session.config_.audioOffset),
                 [this] { return framesFor(session_.elapsed()); }) {
        mixer_.setOffset(session.config_.audioOffset);
    }

    Status open(IAudioBackend& backend, const std::vector<AudioInputConfig>& inputs) {
        std::vector<IAudioSink*> sinks;
        sinks.reserve(inputs.size());
        for (const auto& input : inputs) {
            sinks.push_back(&mixer_.addInput(input.source.description, input.gain));
        }
        for (std::size_t i = 0; i < inputs.size(); ++i) {
            captures_.push_back(backend.createCapture());
            if (const Status status = captures_.back()->start(inputs[i].source, format_, *sinks[i]);
                !status) {
                return status;
            }
        }
        return {};
    }

    void begin() {
        mixer_.setActive(true);
        thread_ = std::jthread([this](const std::stop_token& stop) { run(stop); });
    }
    void setActive(bool active) { mixer_.setActive(active); }

    /// Stops the thread after padding the track up to \p end.
    std::optional<Error> finish(Clock::duration end) {
        if (thread_.joinable()) {
            thread_.request_stop();
            thread_.join();
        }
        captures_.clear();
        if (!error_) {
            write(framesFor(end));
        }
        return error_;
    }

    [[nodiscard]] float peak() const { return mixer_.peak(); }
    [[nodiscard]] std::vector<std::string> takeLostSources() { return mixer_.takeLostSources(); }
    [[nodiscard]] bool failed() const { return failed_.load(); }

private:
    [[nodiscard]] std::int64_t framesFor(Clock::duration duration) const {
        return duration_cast<std::chrono::microseconds>(duration).count() * format_.sampleRate /
               1'000'000;
    }

    void run(const std::stop_token& stop) {
        while (!stop.stop_requested() && !error_) {
            std::this_thread::sleep_for(kAudioPeriod);
            // Lagging behind real time gives late sources a chance to deliver.
            write(framesFor(session_.elapsed() - lag_));
        }
    }

    void write(std::int64_t targetFrames) {
        if (targetFrames <= writtenFrames_) {
            return;
        }
        const auto samples = mixer_.mix(static_cast<std::size_t>(targetFrames - writtenFrames_));
        writtenFrames_ = targetFrames;
        if (const Status status = session_.deps_.writer->writeAudio(samples); !status) {
            error_ = status.error();
            failed_.store(true);
            session_.wake_.notify_all();
        }
    }

    RecordingSession& session_;
    AudioFormat format_;
    std::chrono::milliseconds lag_; ///< Distance kept behind the recording clock.
    AudioMixer mixer_;
    std::vector<std::unique_ptr<IAudioCapture>> captures_;
    std::int64_t writtenFrames_ = 0;
    std::optional<Error> error_; ///< Owned by the audio thread until it is joined.
    std::atomic<bool> failed_{false};
    std::jthread thread_;
};

RecordingSession::RecordingSession(RecordingConfig config, RecordingDependencies dependencies,
                                   StateObserver observer)
    : config_(std::move(config)), deps_(std::move(dependencies)), observer_(std::move(observer)) {}

RecordingSession::~RecordingSession() = default;

bool RecordingSession::apply(RecordingEvent event) {
    RecordingState reached;
    {
        const std::lock_guard lock(mutex_);
        const auto next = nextState(state_, event);
        if (!next) {
            logDebug("application.recording", "event ignored",
                     {{"state", std::string(toString(state_))},
                      {"event", std::string(toString(event))}});
            return false;
        }
        const auto now = Clock::now();
        switch (event) {
        case RecordingEvent::Started:
            clock_.start(now);
            break;
        case RecordingEvent::Pause:
            clock_.pause(now);
            break;
        case RecordingEvent::Resume:
            clock_.resume(now);
            break;
        case RecordingEvent::Stop:
            clock_.pause(now);
            break; // Freezes the final duration.
        default:
            break;
        }
        state_ = *next;
        reached = *next;
    }
    logInfo("application.recording", "state changed", {{"state", std::string(toString(reached))}});
    if (observer_) {
        observer_(reached);
    }
    return true;
}

Clock::duration RecordingSession::elapsed() const {
    const std::lock_guard lock(mutex_);
    return clock_.elapsed(Clock::now());
}

void RecordingSession::pause() {
    if (apply(RecordingEvent::Pause)) {
        if (audio_) {
            audio_->setActive(false);
        }
        wake_.notify_all();
    }
}

void RecordingSession::resume() {
    if (apply(RecordingEvent::Resume)) {
        if (audio_) {
            audio_->setActive(true);
        }
        wake_.notify_all();
    }
}

void RecordingSession::stop() {
    apply(RecordingEvent::Stop);
    stop_.request_stop();
    wake_.notify_all();
}

RecordingStatus RecordingSession::status() const {
    const std::lock_guard lock(mutex_);
    RecordingStatus snapshot = status_;
    snapshot.state = state_;
    if (state_ != RecordingState::Idle && state_ != RecordingState::Starting) {
        snapshot.duration = duration_cast<std::chrono::milliseconds>(clock_.elapsed(Clock::now()));
        snapshot.audioPeak = audio_ ? audio_->peak() : 0.0F;
    }
    snapshot.bytes = deps_.writer->bytesWritten();
    return snapshot;
}

Result<RecordingSummary> RecordingSession::run() {
    if (!apply(RecordingEvent::Start)) {
        return Error(ErrorCode::InvalidState, "a recording session can run only once");
    }
    auto result = record();
    if (!result) {
        logError("application.recording", result.error());
        deps_.capture->stop();
        apply(RecordingEvent::Fail);
    }
    return result;
}

Result<RecordingSummary> RecordingSession::record() {
    if (const Status valid = config_.encoding.validate(); !valid) {
        return valid.error();
    }
    const FilenameContext naming{std::chrono::system_clock::now(),
                                 std::string(toString(config_.capture.target.kind)),
                                 config_.applicationName, 1};
    const auto destination =
        config_.output.resolve(naming, extensionOf(config_.encoding.container));
    if (!destination) {
        return destination.error();
    }

    config_.capture.framesPerSecond = config_.encoding.framesPerSecond;
    mailbox_ = std::make_unique<FrameMailbox>();
    const auto stream = deps_.capture->start(config_.capture, *mailbox_, stop_.get_token());
    if (!stream) {
        return stream.error();
    }

    auto file = PendingFile::create(*destination);
    if (!file) {
        return file.error();
    }
    const auto encoder = deps_.writer->open(
        {file->temporaryPath(), config_.encoding, stream->size, !config_.audio.empty()});
    if (!encoder) {
        return encoder.error();
    }
    {
        const std::lock_guard lock(mutex_);
        status_.encoder = *encoder;
        status_.destination = *destination;
        status_.hasAudio = !config_.audio.empty();
    }

    if (!config_.audio.empty()) {
        if (!deps_.audio) {
            return Error(ErrorCode::AudioUnavailable, "no audio backend is available");
        }
        auto pipeline = std::make_unique<AudioPipeline>(
            *this, AudioFormat{config_.encoding.audioSampleRate, config_.encoding.audioChannels});
        if (const Status status = pipeline->open(*deps_.audio, config_.audio); !status) {
            return status.error();
        }
        const std::lock_guard lock(mutex_);
        audio_ = std::move(pipeline);
    }
    if (stop_.stop_requested() || !apply(RecordingEvent::Started)) {
        return Error(ErrorCode::Cancelled, "the recording was stopped before it started");
    }
    if (audio_) {
        audio_->begin();
    }

    std::optional<Error> interruption = encodeLoop();
    apply(RecordingEvent::Stop); // No-op when the user already requested it.
    deps_.capture->stop();
    if (audio_) {
        if (const auto failure = audio_->finish(elapsed()); failure && !interruption) {
            interruption = failure;
        }
    }
    const Status finished = deps_.writer->finish();
    if (!finished && !interruption) {
        interruption = finished.error();
    }

    const RecordingStatus last = status();
    if (last.encodedFrames == 0) {
        return interruption ? *interruption
                            : Error(ErrorCode::EncodingFailed, "no video frame was recorded");
    }
    // Even an interrupted recording is valuable: publish whatever was finalized.
    if (const Status published = file->commit(config_.output.mayOverwrite()); !published) {
        return published.error();
    }
    apply(RecordingEvent::Finished);
    if (interruption) {
        logWarning("application.recording", "recording ended early",
                   {{"reason", interruption->describe()}});
    }
    return RecordingSummary{*destination,       last.duration, last.encodedFrames,
                            last.droppedFrames, *encoder,      interruption};
}

std::optional<Error> RecordingSession::checkLimits() {
    const auto now = Clock::now();
    if (now < nextLimitCheck_) {
        return std::nullopt;
    }
    nextLimitCheck_ = now + kLimitCheckPeriod;
    std::error_code ec;
    const auto space = std::filesystem::space(status_.destination.parent_path(), ec);
    if (!ec && space.available < config_.output.minimumFreeBytes) {
        return Error(ErrorCode::InsufficientDiskSpace, "the disk is almost full");
    }
    return std::nullopt;
}

std::optional<Error> RecordingSession::encodeLoop() {
    auto& mailbox = static_cast<FrameMailbox&>(*mailbox_);
    const std::chrono::nanoseconds interval =
        std::chrono::nanoseconds(1s) / config_.encoding.framesPerSecond;
    std::int64_t nextIndex = 0;
    auto lastEncoded = Clock::now();
    double fps = 0.0;

    while (!stop_.stop_requested()) {
        {
            // Sleep until the presentation time of frame nextIndex on the recording clock.
            std::unique_lock lock(mutex_);
            const auto interrupted = [this] {
                return stop_.stop_requested() || (audio_ && audio_->failed());
            };
            if (state_ == RecordingState::Paused) {
                wake_.wait(lock, [&] { return interrupted() || state_ != RecordingState::Paused; });
                continue;
            }
            const auto wait = nextIndex * interval - clock_.elapsed(Clock::now());
            if (wait > 0ns && wake_.wait_for(lock, wait, [&] {
                    return interrupted() || state_ != RecordingState::Recording;
                })) {
                if (audio_ && audio_->failed()) {
                    return std::nullopt; // finish() reports the audio error.
                }
                continue;
            }
        }
        if (const auto ended = mailbox.endReason()) {
            return ended;
        }
        if (auto limit = checkLimits()) {
            return limit;
        }
        const auto now = elapsed();
        if ((config_.maximumDuration > 0s && now >= config_.maximumDuration) ||
            (config_.maximumBytes > 0 && deps_.writer->bytesWritten() >= config_.maximumBytes)) {
            logInfo("application.recording", "the automatic stop limit was reached");
            return std::nullopt;
        }

        // If encoding fell behind, skip indices so that timestamps stay truthful.
        const std::int64_t due = now / interval;
        const std::int64_t index = std::max(nextIndex, due);
        const Image* image = mailbox.take();
        const FrameView view = image ? image->view() : FrameView{};
        if (const Status status = deps_.writer->writeVideo(image ? &view : nullptr, index);
            !status) {
            return status.error();
        }
        const auto encodedAt = Clock::now();
        const double seconds = std::chrono::duration<double>(encodedAt - lastEncoded).count();
        lastEncoded = encodedAt;
        if (seconds > 0.0) {
            fps = fps == 0.0 ? 1.0 / seconds : fps + kFpsSmoothing * (1.0 / seconds - fps);
        }
        // Before taking mutex_: audio threads hold a mixer lock while they ask for elapsed().
        auto lost = audio_ ? audio_->takeLostSources() : std::vector<std::string>{};
        const std::lock_guard lock(mutex_);
        status_.droppedFrames += static_cast<std::uint64_t>(index - nextIndex);
        ++status_.encodedFrames;
        status_.measuredFps = fps;
        std::move(lost.begin(), lost.end(), std::back_inserter(status_.lostAudioSources));
        nextIndex = index + 1;
    }
    return std::nullopt;
}

} // namespace lcs
