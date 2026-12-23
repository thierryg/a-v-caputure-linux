// SPDX-License-Identifier: MIT
/// \file MediaPlayer.h
/// \brief Plays a recording: pictures through a callback, sound through an IPlaybackSink.
#pragma once

#include "core/Result.h"
#include "domain/Image.h"
#include "playback/AudioSink.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <stop_token>
#include <thread>

namespace lcs {

namespace ffmpeg {
class StreamDecoder;
}

/// One thread decodes the pictures and one the sound. Both follow a common clock, which the
/// sound corrects because the ear notices a gap sooner than the eye. Without a sound device
/// the video plays silently. All member functions belong to the owner's thread.
class MediaPlayer {
public:
    using Time = std::chrono::microseconds;

    /// Called on the threads of the player. They must not call the player.
    struct Listener {
        std::function<void(Image)> frame;
        std::function<void()> finished; ///< The end was reached; play() starts again.
        std::function<void(const Error&)> failed;
    };

    /// Starts paused and delivers the first picture.
    [[nodiscard]] static Result<std::unique_ptr<MediaPlayer>>
    open(const std::filesystem::path& file, Listener listener,
         AudioSinkFactory sinkFactory = openAudioSink);
    ~MediaPlayer();
    MediaPlayer(const MediaPlayer&) = delete;
    MediaPlayer& operator=(const MediaPlayer&) = delete;

    void play();
    void pause();
    void seek(Time position);
    void setMuted(bool muted) { muted_ = muted; }
    /// Pictures are reduced to fit; applies from the next one on.
    void setBounds(Size bounds);

    [[nodiscard]] bool playing() const;
    [[nodiscard]] Time position() const;
    [[nodiscard]] Time duration() const { return duration_; }
    [[nodiscard]] bool hasAudio() const { return audio_ != nullptr; }

private:
    MediaPlayer(Listener listener, AudioSinkFactory sinkFactory);

    void videoLoop(const std::stop_token& stop);
    void audioLoop(const std::stop_token& stop);
    /// Plays from \p start until the epoch changes or the sound ends.
    [[nodiscard]] Status playAudio(const std::stop_token& stop, IPlaybackSink& sink,
                                   std::uint64_t epoch, Time start);
    void finish(std::uint64_t epoch, const std::optional<Error>& error);

    // The caller holds mutex_.
    [[nodiscard]] bool running() const { return playing_ && readyEpoch_ == videoEpoch_; }
    [[nodiscard]] Time now() const;
    void setClock(Time position);
    void restartAt(Time position);

    const Listener listener_;
    const AudioSinkFactory sinkFactory_;
    std::unique_ptr<ffmpeg::StreamDecoder> video_;
    std::unique_ptr<ffmpeg::StreamDecoder> audio_;
    Time duration_{0};
    std::atomic<bool> muted_{false};

    mutable std::mutex mutex_;
    std::condition_variable_any changed_;
    bool playing_ = false;
    bool atEnd_ = false;
    Time anchor_{0}; ///< Position at anchorTime_; the clock runs from there.
    Clock::time_point anchorTime_{};
    std::uint64_t videoEpoch_ = 1; ///< Raised by each seek.
    std::uint64_t readyEpoch_ = 0; ///< The clock waits until the target picture is shown.
    std::uint64_t audioEpoch_ = 1; ///< Raised by each seek and each start.
    Size bounds_;

    std::jthread videoThread_; ///< Last members: joined before anything they use is destroyed.
    std::jthread audioThread_;
};

} // namespace lcs
