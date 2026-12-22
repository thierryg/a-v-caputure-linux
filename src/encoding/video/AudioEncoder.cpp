// SPDX-License-Identifier: MIT
#include "encoding/video/Ffmpeg.h"

#include <algorithm>
#include <array>
#include <vector>

// The channel layout API changed in FFmpeg 5.1.
#define LCS_FFMPEG_NEW_LAYOUT (LIBAVUTIL_VERSION_INT >= AV_VERSION_INT(57, 28, 100))

namespace lcs::ffmpeg {
namespace {

constexpr int kDefaultFrameSamples = 1024; ///< For codecs that accept any frame size.

struct AudioEncoderChoice {
    std::array<const char*, 2> names;
    AVSampleFormat format;
};

AudioEncoderChoice choiceFor(AudioCodec codec) {
    switch (codec) {
    case AudioCodec::Aac:
        return {{"aac", nullptr}, AV_SAMPLE_FMT_FLTP};
    case AudioCodec::Opus:
        return {{"libopus", nullptr}, AV_SAMPLE_FMT_FLT};
    case AudioCodec::Flac:
        return {{"flac", nullptr}, AV_SAMPLE_FMT_S16};
    case AudioCodec::Pcm:
        return {{"pcm_s16le", nullptr}, AV_SAMPLE_FMT_S16};
    }
    return {{"aac", nullptr}, AV_SAMPLE_FMT_FLTP};
}

} // namespace

Status AudioEncoder::open(const VideoEncodingOptions& options, bool globalHeader) {
    const auto choice = choiceFor(options.audioCodec);
    const AVCodec* encoder = avcodec_find_encoder_by_name(choice.names[0]);
    if (!encoder) {
        return Error(ErrorCode::UnsupportedCodec,
                     std::string("FFmpeg was built without the ") + choice.names[0] + " encoder");
    }
    codec_.reset(avcodec_alloc_context3(encoder));
    packet_.reset(av_packet_alloc());
    if (!codec_ || !packet_) {
        return Error(ErrorCode::EncoderInitFailed,
                     "out of memory while creating the audio encoder");
    }
    channels_ = options.audioChannels;
    codec_->sample_fmt = choice.format;
    codec_->sample_rate = options.audioSampleRate;
    codec_->time_base = {1, options.audioSampleRate};
    codec_->bit_rate = std::int64_t{options.audioBitrateKbps} * 1000;
    if (globalHeader) {
        codec_->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
    }
    SwrContext* resampler = nullptr;
#if LCS_FFMPEG_NEW_LAYOUT
    av_channel_layout_default(&codec_->ch_layout, channels_);
    swr_alloc_set_opts2(&resampler, &codec_->ch_layout, choice.format, options.audioSampleRate,
                        &codec_->ch_layout, AV_SAMPLE_FMT_FLT, options.audioSampleRate, 0, nullptr);
#else
    codec_->channels = channels_;
    codec_->channel_layout = static_cast<std::uint64_t>(av_get_default_channel_layout(channels_));
    const auto layout = static_cast<std::int64_t>(codec_->channel_layout);
    resampler = swr_alloc_set_opts(nullptr, layout, choice.format, options.audioSampleRate, layout,
                                   AV_SAMPLE_FMT_FLT, options.audioSampleRate, 0, nullptr);
#endif
    resampler_.reset(resampler);
    if (!resampler_ || swr_init(resampler_.get()) < 0) {
        return Error(ErrorCode::EncoderInitFailed, "cannot initialize the sample format converter");
    }
    if (const int result = avcodec_open2(codec_.get(), encoder, nullptr); result < 0) {
        return makeError(ErrorCode::EncoderInitFailed,
                         std::string("cannot open ") + choice.names[0], result);
    }
    frameSamples_ = codec_->frame_size > 0 ? codec_->frame_size : kDefaultFrameSamples;
    fifo_.reset(av_audio_fifo_alloc(choice.format, channels_, frameSamples_ * 4));
    if (!fifo_) {
        return Error(ErrorCode::EncoderInitFailed, "cannot allocate the audio FIFO");
    }
    return {};
}

Status AudioEncoder::encode(std::span<const float> interleaved, const PacketSink& sink) {
    const int samples = static_cast<int>(interleaved.size()) / channels_;
    if (samples == 0) {
        return {};
    }
    std::uint8_t** planes = nullptr;
    int result = av_samples_alloc_array_and_samples(&planes, nullptr, channels_, samples,
                                                    codec_->sample_fmt, 0);
    if (result < 0) {
        return makeError(ErrorCode::EncodingFailed, "cannot allocate audio samples", result);
    }
    const auto release = [](std::uint8_t** p) {
        av_freep(&p[0]);
        av_freep(&p);
    };
    const std::unique_ptr<std::uint8_t*, decltype(release)> guard(planes, release);
    const std::uint8_t* input = reinterpret_cast<const std::uint8_t*>(interleaved.data());
    result = swr_convert(resampler_.get(), planes, samples, &input, samples);
    if (result < 0) {
        return makeError(ErrorCode::EncodingFailed, "sample conversion failed", result);
    }
    if (av_audio_fifo_write(fifo_.get(), reinterpret_cast<void**>(planes), result) < result) {
        return Error(ErrorCode::EncodingFailed, "the audio FIFO overflowed");
    }
    return drainFifo(false, sink);
}

Status AudioEncoder::drainFifo(bool includePartialFrame, const PacketSink& sink) {
    while (av_audio_fifo_size(fifo_.get()) >= (includePartialFrame ? 1 : frameSamples_)) {
        const FramePtr frame(av_frame_alloc());
        if (!frame) {
            return Error(ErrorCode::EncodingFailed, "out of memory");
        }
        frame->nb_samples = std::min(frameSamples_, av_audio_fifo_size(fifo_.get()));
        frame->format = codec_->sample_fmt;
        frame->sample_rate = codec_->sample_rate;
#if LCS_FFMPEG_NEW_LAYOUT
        av_channel_layout_copy(&frame->ch_layout, &codec_->ch_layout);
#else
        frame->channel_layout = codec_->channel_layout;
        frame->channels = codec_->channels;
#endif
        if (const int result = av_frame_get_buffer(frame.get(), 0); result < 0) {
            return makeError(ErrorCode::EncodingFailed, "cannot allocate an audio frame", result);
        }
        av_audio_fifo_read(fifo_.get(), reinterpret_cast<void**>(frame->data), frame->nb_samples);
        frame->pts = nextPts_;
        nextPts_ += frame->nb_samples;
        if (const Status status = encodeAndDrain(*codec_, frame.get(), *packet_, sink); !status) {
            return status;
        }
    }
    return {};
}

Status AudioEncoder::flush(const PacketSink& sink) {
    if (const Status status = drainFifo(true, sink); !status) {
        return status;
    }
    return encodeAndDrain(*codec_, nullptr, *packet_, sink);
}

} // namespace lcs::ffmpeg
