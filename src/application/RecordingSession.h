// SPDX-License-Identifier: MIT
/// \file RecordingSession.h
/// \brief Video use case: orchestrates capture, audio mixing, encoding, and storage.
#pragma once

#include "application/OutputPolicy.h"
#include "audio/AudioCapture.h"
#include "capture/interfaces/CaptureBackend.h"
#include "domain/RecordingState.h"
#include "encoding/video/MediaWriter.h"

#include <atomic>
#include <condition_variable>
#include <functional>
#include <mutex>

namespace lcs {

struct AudioInputConfig {
    AudioSource source;
    float gain = 1.0F;
};

struct RecordingConfig {
    VideoCaptureRequest capture;
    VideoEncodingOptions encoding;
    std::vector<AudioInputConfig> audio;
    std::chrono::milliseconds audioOffset{0}; ///< Positive values delay the audio.
    std::chrono::milliseconds audioBuffer{120};
    std::chrono::seconds maximumDuration{0}; ///< 0 = unlimited.
    std::uint64_t maximumBytes = 0;          ///< 0 = unlimited.
    OutputPolicy output;
    std::string applicationName; ///< For the {app} placeholder.
};

/// Snapshot shown by the user interface.
struct RecordingStatus {
    RecordingState state = RecordingState::Idle;
    std::chrono::milliseconds duration{0};
    std::uint64_t bytes = 0;
    std::uint64_t encodedFrames = 0;
    std::uint64_t droppedFrames = 0;
    double measuredFps = 0.0;
    float audioPeak = 0.0F;
    bool hasAudio = false;
    std::vector<std::string> lostAudioSources;
    EncoderSelection encoder;
    std::filesystem::path destination;
};

struct RecordingSummary {
    std::filesystem::path path;
    std::chrono::milliseconds duration{0};
    std::uint64_t encodedFrames = 0;
    std::uint64_t droppedFrames = 0;
    EncoderSelection encoder;
    /// Set when the recording ended early but the file is valid.
    std::optional<Error> interruption;
};

/// Collaborators, injected so that tests can replace each of them.
struct RecordingDependencies {
    std::unique_ptr<IVideoCapture> capture;
    IAudioBackend* audio = nullptr; ///< Required only when audio inputs are configured.
    std::unique_ptr<IMediaWriter> writer;
};

/// One recording, from start to published file. Single use.
///
/// run() executes on a worker thread and doubles as the video encoding thread.
/// All other public methods are thread-safe.
class RecordingSession {
public:
    using StateObserver = std::function<void(RecordingState)>;

    RecordingSession(RecordingConfig config, RecordingDependencies dependencies,
                     StateObserver observer = {});
    ~RecordingSession();
    RecordingSession(const RecordingSession&) = delete;
    RecordingSession& operator=(const RecordingSession&) = delete;

    /// Blocks until stop() is called, a limit is reached, or an error occurs.
    [[nodiscard]] Result<RecordingSummary> run();

    void pause();
    void resume();
    void stop();

    [[nodiscard]] RecordingStatus status() const;

private:
    class AudioPipeline;

    [[nodiscard]] Result<RecordingSummary> record();
    /// Encodes until something ends the recording. \return the interruption, if any.
    [[nodiscard]] std::optional<Error> encodeLoop();
    [[nodiscard]] std::optional<Error> checkLimits();
    bool apply(RecordingEvent event);
    [[nodiscard]] Clock::duration elapsed() const;

    RecordingConfig config_;
    RecordingDependencies deps_;
    StateObserver observer_;
    std::unique_ptr<IFrameSink> mailbox_;
    std::unique_ptr<AudioPipeline> audio_;

    mutable std::mutex mutex_; ///< Guards everything below.
    std::condition_variable_any wake_;
    std::stop_source stop_;
    RecordingState state_ = RecordingState::Idle;
    RecordingClock clock_;
    RecordingStatus status_;
    Clock::time_point nextLimitCheck_{};
};

} // namespace lcs
