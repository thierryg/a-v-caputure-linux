// SPDX-License-Identifier: MIT
#include "playback/MediaPlayer.h"

#include "core/Logger.h"
#include "playback/StreamDecoder.h"

#include <algorithm>
#include <array>
#include <vector>

namespace lcs {
namespace {

using namespace std::chrono_literals;

/// A picture this late is skipped, unless the display would stand still for too long.
constexpr auto kLate = 100ms;
constexpr auto kLongestFreeze = 500ms;
/// Smaller differences between sound and clock are measurement noise.
constexpr auto kTolerance = 40ms;
/// Sound is not written earlier than this before it is due.
constexpr auto kAudioLead = 200ms;
constexpr std::size_t kChunkFrames = kPlaybackRate / 100;

ffmpeg::ResamplerPtr makeResampler(const AVFrame& frame) {
    SwrContext* context = nullptr;
#if LIBAVUTIL_VERSION_INT >= AV_VERSION_INT(57, 28, 100)
    AVChannelLayout output;
    av_channel_layout_default(&output, kPlaybackChannels);
    swr_alloc_set_opts2(&context, &output, AV_SAMPLE_FMT_S16, kPlaybackRate, &frame.ch_layout,
                        static_cast<AVSampleFormat>(frame.format), frame.sample_rate, 0, nullptr);
#else
    const std::int64_t input = frame.channel_layout != 0
                                   ? static_cast<std::int64_t>(frame.channel_layout)
                                   : av_get_default_channel_layout(frame.channels);
    context = swr_alloc_set_opts(
        nullptr, av_get_default_channel_layout(kPlaybackChannels), AV_SAMPLE_FMT_S16, kPlaybackRate,
        input, static_cast<AVSampleFormat>(frame.format), frame.sample_rate, 0, nullptr);
#endif
    ffmpeg::ResamplerPtr resampler(context);
    if (!resampler || swr_init(resampler.get()) < 0) {
        return nullptr;
    }
    return resampler;
}

MediaPlayer::Time durationOf(std::size_t frames) {
    return MediaPlayer::Time(static_cast<std::int64_t>(frames) * 1'000'000 / kPlaybackRate);
}

} // namespace

MediaPlayer::MediaPlayer(Listener listener, AudioSinkFactory sinkFactory)
    : listener_(std::move(listener)), sinkFactory_(std::move(sinkFactory)) {}

Result<std::unique_ptr<MediaPlayer>> MediaPlayer::open(const std::filesystem::path& file,
                                                       Listener listener,
                                                       AudioSinkFactory sinkFactory) {
    auto video = ffmpeg::StreamDecoder::open(file, AVMEDIA_TYPE_VIDEO);
    if (!video) {
        return video.error();
    }
    std::unique_ptr<MediaPlayer> player(
        new MediaPlayer(std::move(listener), std::move(sinkFactory)));
    player->duration_ = video->duration();
    player->video_ = std::make_unique<ffmpeg::StreamDecoder>(std::move(*video));
    if (auto audio = ffmpeg::StreamDecoder::open(file, AVMEDIA_TYPE_AUDIO)) {
        player->audio_ = std::make_unique<ffmpeg::StreamDecoder>(std::move(*audio));
    } else if (audio.error().code() != ErrorCode::SourceUnavailable) {
        logWarning("playback", "the sound cannot be decoded",
                   {{"error", audio.error().describe()}});
    }
    auto* self = player.get();
    player->videoThread_ =
        std::jthread([self](const std::stop_token& stop) { self->videoLoop(stop); });
    if (player->audio_) {
        player->audioThread_ =
            std::jthread([self](const std::stop_token& stop) { self->audioLoop(stop); });
    }
    return player;
}

MediaPlayer::~MediaPlayer() = default;

MediaPlayer::Time MediaPlayer::now() const {
    Time position = anchor_;
    if (running()) {
        position += std::chrono::duration_cast<Time>(Clock::now() - anchorTime_);
    }
    return duration_ > Time{0} ? std::clamp(position, Time{0}, duration_)
                               : std::max(position, Time{0});
}

void MediaPlayer::setClock(Time position) {
    anchor_ = position;
    anchorTime_ = Clock::now();
}

void MediaPlayer::restartAt(Time position) {
    setClock(position);
    atEnd_ = false;
    ++videoEpoch_;
    ++audioEpoch_;
}

void MediaPlayer::play() {
    {
        const std::lock_guard lock(mutex_);
        if (playing_) {
            return;
        }
        if (atEnd_) {
            restartAt(Time{0});
        }
        setClock(now());
        playing_ = true;
        ++audioEpoch_;
    }
    changed_.notify_all();
}

void MediaPlayer::pause() {
    {
        const std::lock_guard lock(mutex_);
        setClock(now());
        playing_ = false;
    }
    changed_.notify_all();
}

void MediaPlayer::seek(Time position) {
    {
        const std::lock_guard lock(mutex_);
        restartAt(std::clamp(position, Time{0}, std::max(duration_, Time{0})));
    }
    changed_.notify_all();
}

void MediaPlayer::setBounds(Size bounds) {
    const std::lock_guard lock(mutex_);
    bounds_ = bounds;
}

bool MediaPlayer::playing() const {
    const std::lock_guard lock(mutex_);
    return playing_;
}

MediaPlayer::Time MediaPlayer::position() const {
    const std::lock_guard lock(mutex_);
    return now();
}

void MediaPlayer::finish(std::uint64_t epoch, const std::optional<Error>& error) {
    {
        const std::lock_guard lock(mutex_);
        if (epoch != videoEpoch_) {
            return; // The user went elsewhere in the meantime.
        }
        readyEpoch_ = epoch;
        setClock(duration_ > Time{0} ? duration_ : now());
        playing_ = false;
        atEnd_ = true;
    }
    changed_.notify_all();
    if (error) {
        logError("playback", *error);
        if (listener_.failed) {
            listener_.failed(*error);
        }
    } else if (listener_.finished) {
        listener_.finished();
    }
}

void MediaPlayer::videoLoop(const std::stop_token& stop) {
    ffmpeg::FramePtr frame(av_frame_alloc());
    ffmpeg::FramePtr following(av_frame_alloc());
    if (!frame || !following) {
        return;
    }
    ffmpeg::PictureConverter converter;
    std::uint64_t epoch = 0;
    bool pending = false; // frame holds a picture that is not shown yet.
    bool ended = false;
    Time time{0};
    auto lastShown = Clock::now();

    const auto show = [&](Size bounds) -> Status {
        auto image = converter.convert(*frame, bounds);
        if (!image) {
            return image.error();
        }
        lastShown = Clock::now();
        if (listener_.frame) {
            listener_.frame(std::move(*image));
        }
        return {};
    };
    /// Shows the picture at \p target, or the last one before the end.
    const auto jump = [&](Time target, Size bounds) -> Status {
        if (const Status status = video_->seek(target); !status) {
            return status;
        }
        bool found = false;
        while (!stop.stop_requested()) {
            const auto decoded = video_->next(*following);
            if (!decoded) {
                return decoded.error();
            }
            if (!*decoded) {
                break;
            }
            std::swap(frame, following);
            found = true;
            time = video_->timeOf(*frame);
            if (time + 1ms >= target) { // Container time stamps are rounded.
                break;
            }
        }
        return found ? show(bounds) : Status{};
    };

    while (!stop.stop_requested()) {
        std::unique_lock lock(mutex_);
        const Size bounds = bounds_;
        if (epoch != videoEpoch_) {
            epoch = videoEpoch_;
            const Time target = now();
            lock.unlock();
            pending = false;
            ended = false;
            if (const Status status = jump(target, bounds); !status) {
                finish(epoch, status.error());
                ended = true;
                continue;
            }
            lock.lock();
            if (epoch == videoEpoch_) {
                readyEpoch_ = epoch;
                setClock(anchor_);
            }
            lock.unlock();
            changed_.notify_all();
            continue;
        }
        const auto redirected = [&] { return epoch != videoEpoch_; };
        if (!running()) {
            changed_.wait(lock, stop, [&] { return redirected() || running(); });
            continue;
        }
        if (!pending && !ended) {
            lock.unlock();
            const auto decoded = video_->next(*frame);
            if (!decoded) {
                finish(epoch, decoded.error());
                ended = true;
                continue;
            }
            pending = *decoded;
            ended = !*decoded;
            if (pending) {
                time = video_->timeOf(*frame);
            }
            continue;
        }
        // After the last picture, the sound may go on until the end of the file.
        const Time remaining = (ended ? std::max(duration_, time) : time) - now();
        if (remaining > Time{0} && !(ended && duration_ == Time{0})) {
            changed_.wait_for(lock, stop, remaining, [&] { return redirected() || !running(); });
            continue;
        }
        lock.unlock();
        if (ended) {
            finish(epoch, std::nullopt);
            continue;
        }
        pending = false;
        if (-remaining > kLate && Clock::now() - lastShown < kLongestFreeze) {
            continue;
        }
        if (const Status status = show(bounds); !status) {
            finish(epoch, status.error());
            ended = true;
        }
    }
}

void MediaPlayer::audioLoop(const std::stop_token& stop) {
    std::unique_ptr<IPlaybackSink> sink;
    std::uint64_t epoch = 0;
    while (true) {
        Time start{0};
        {
            std::unique_lock lock(mutex_);
            if (!changed_.wait(lock, stop, [&] { return running() && epoch != audioEpoch_; })) {
                return;
            }
            epoch = audioEpoch_;
            start = now();
        }
        if (!sink) {
            auto opened = sinkFactory_();
            if (!opened) {
                logWarning("playback", "no sound output; playing silently",
                           {{"error", opened.error().describe()}});
                return;
            }
            sink = std::move(*opened);
        }
        if (const Status status = playAudio(stop, *sink, epoch, start); !status) {
            logWarning("playback", "the sound stopped", {{"error", status.error().describe()}});
            sink.reset(); // Opened again after the next start.
        }
    }
}

Status MediaPlayer::playAudio(const std::stop_token& stop, IPlaybackSink& sink, std::uint64_t epoch,
                              Time start) {
    if (Status status = audio_->seek(start); !status) {
        return status;
    }
    const ffmpeg::FramePtr frame(av_frame_alloc());
    if (!frame) {
        return Error(ErrorCode::Internal, "out of memory");
    }
    ffmpeg::ResamplerPtr resampler;
    std::vector<std::int16_t> samples;
    const auto current = [&] { return running() && epoch == audioEpoch_; };
    while (!stop.stop_requested()) {
        const auto decoded = audio_->next(*frame);
        if (!decoded) {
            return decoded.error();
        }
        if (!*decoded) {
            return {}; // What is in the buffer still plays.
        }
        if (!resampler && !(resampler = makeResampler(*frame))) {
            return Error(ErrorCode::UnsupportedFormat, "cannot convert the sound");
        }
        Time time = audio_->timeOf(*frame) -
                    durationOf(static_cast<std::size_t>(
                        std::max<std::int64_t>(0, swr_get_delay(resampler.get(), kPlaybackRate))));
        const int capacity = swr_get_out_samples(resampler.get(), frame->nb_samples);
        samples.resize(static_cast<std::size_t>(std::max(0, capacity)) * kPlaybackChannels);
        std::array<std::uint8_t*, 1> output{reinterpret_cast<std::uint8_t*>(samples.data())};
        const int converted =
            swr_convert(resampler.get(), output.data(), capacity,
                        const_cast<const std::uint8_t**>(frame->extended_data), frame->nb_samples);
        if (converted < 0) {
            return ffmpeg::makeError(ErrorCode::UnsupportedFormat, "cannot convert the sound",
                                     converted);
        }
        std::span<const std::int16_t> rest(samples.data(),
                                           static_cast<std::size_t>(converted) * kPlaybackChannels);
        if (time < start) { // Decoding began at an earlier key frame.
            const auto skipped = std::min<std::size_t>(
                static_cast<std::size_t>((start - time).count() * kPlaybackRate / 1'000'000),
                static_cast<std::size_t>(converted));
            rest = rest.subspan(skipped * kPlaybackChannels);
            time += durationOf(skipped);
        }
        while (!rest.empty()) {
            {
                std::unique_lock lock(mutex_);
                while (current() && !stop.stop_requested() && time - now() > kAudioLead) {
                    changed_.wait_for(lock, stop, time - now() - kAudioLead,
                                      [&] { return !current(); });
                }
                if (!current() || stop.stop_requested()) {
                    lock.unlock();
                    sink.flush();
                    return {};
                }
            }
            const auto chunk = rest.first(std::min(rest.size(), kChunkFrames * kPlaybackChannels));
            static constexpr std::array<std::int16_t, kChunkFrames * kPlaybackChannels> kSilence{};
            if (Status status =
                    sink.write(muted_ ? std::span(kSilence).first(chunk.size()) : chunk);
                !status) {
                return status;
            }
            rest = rest.subspan(chunk.size());
            time += durationOf(chunk.size() / kPlaybackChannels);
            const Time audible = time - sink.latency();
            const std::lock_guard lock(mutex_);
            if (current() && std::chrono::abs(audible - now()) > kTolerance) {
                setClock(audible);
                changed_.notify_all();
            }
        }
    }
    return {};
}

} // namespace lcs
