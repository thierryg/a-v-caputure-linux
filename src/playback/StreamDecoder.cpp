// SPDX-License-Identifier: MIT
#include "playback/StreamDecoder.h"

#include <algorithm>
#include <cmath>

namespace lcs::ffmpeg {
namespace {

constexpr AVRational kMicroseconds{1, 1'000'000};

Size fitted(Size size, Size bounds) {
    if (bounds.width <= 0 || bounds.height <= 0) {
        return size;
    }
    const double scale = std::min({1.0, static_cast<double>(bounds.width) / size.width,
                                   static_cast<double>(bounds.height) / size.height});
    return {std::max(1, static_cast<int>(std::lround(size.width * scale))),
            std::max(1, static_cast<int>(std::lround(size.height * scale)))};
}

} // namespace

Result<StreamDecoder> StreamDecoder::open(const std::filesystem::path& file, AVMediaType type) {
    installLogBridge();
    StreamDecoder decoder;
    AVFormatContext* raw = nullptr;
    // The prefix keeps a name with a colon from being read as a protocol.
    int result = avformat_open_input(&raw, ("file:" + file.string()).c_str(), nullptr, nullptr);
    decoder.format_.reset(raw);
    if (result >= 0) {
        result = avformat_find_stream_info(raw, nullptr);
    }
    if (result < 0) {
        return makeError(ErrorCode::UnsupportedFormat, "cannot read the media file", result);
    }
    decoder.stream_ = av_find_best_stream(raw, type, -1, -1, nullptr, 0);
    if (decoder.stream_ < 0) {
        return makeError(ErrorCode::SourceUnavailable, "the file has no such stream",
                         decoder.stream_);
    }
    const int video = av_find_best_stream(raw, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
    decoder.seekStream_ = video >= 0 ? video : decoder.stream_;
    for (unsigned i = 0; i < raw->nb_streams; ++i) {
        raw->streams[i]->discard =
            static_cast<int>(i) == decoder.stream_ ? AVDISCARD_DEFAULT : AVDISCARD_ALL;
    }
    const AVStream& stream = *raw->streams[decoder.stream_];
    const AVCodec* codec = avcodec_find_decoder(stream.codecpar->codec_id);
    if (codec == nullptr) {
        return Error(ErrorCode::UnsupportedCodec, "FFmpeg has no decoder for this file");
    }
    decoder.codec_.reset(avcodec_alloc_context3(codec));
    decoder.packet_.reset(av_packet_alloc());
    if (!decoder.codec_ || !decoder.packet_) {
        return Error(ErrorCode::Internal, "out of memory");
    }
    result = avcodec_parameters_to_context(decoder.codec_.get(), stream.codecpar);
    if (result >= 0) {
        decoder.codec_->pkt_timebase = stream.time_base;
        decoder.codec_->thread_count = 0; // One per processor.
        result = avcodec_open2(decoder.codec_.get(), codec, nullptr);
    }
    if (result < 0) {
        return makeError(ErrorCode::UnsupportedCodec, "cannot open the decoder", result);
    }
    return decoder;
}

Result<bool> StreamDecoder::next(AVFrame& frame) {
    for (;;) {
        const int received = avcodec_receive_frame(codec_.get(), &frame);
        if (received >= 0) {
            return true;
        }
        if (received == AVERROR_EOF) {
            return false;
        }
        if (received != AVERROR(EAGAIN)) {
            return makeError(ErrorCode::UnsupportedFormat, "decoding failed", received);
        }
        if (draining_) {
            return false;
        }
        // A file that was cut off ends with an error instead of an end mark; play what is there.
        if (av_read_frame(format_.get(), packet_.get()) < 0) {
            draining_ = true;
            avcodec_send_packet(codec_.get(), nullptr);
            continue;
        }
        if (packet_->stream_index == stream_) {
            const int sent = avcodec_send_packet(codec_.get(), packet_.get());
            if (sent < 0 && sent != AVERROR_INVALIDDATA) { // One damaged packet is skipped.
                av_packet_unref(packet_.get());
                return makeError(ErrorCode::UnsupportedFormat, "decoding failed", sent);
            }
        }
        av_packet_unref(packet_.get());
    }
}

Status StreamDecoder::seek(Microseconds position) {
    const AVStream& stream = *format_->streams[seekStream_];
    const std::int64_t start =
        format_->start_time == AV_NOPTS_VALUE ? 0 : format_->start_time; // In microseconds.
    const std::int64_t target =
        av_rescale_q(position.count() + start, kMicroseconds, stream.time_base);
    const int result = av_seek_frame(format_.get(), seekStream_, target, AVSEEK_FLAG_BACKWARD);
    if (result < 0) {
        return makeError(ErrorCode::UnsupportedFormat, "cannot seek in the file", result);
    }
    avcodec_flush_buffers(codec_.get());
    draining_ = false;
    return {};
}

Microseconds StreamDecoder::timeOf(const AVFrame& frame) const {
    if (frame.best_effort_timestamp == AV_NOPTS_VALUE) {
        return Microseconds{0};
    }
    const std::int64_t start = format_->start_time == AV_NOPTS_VALUE ? 0 : format_->start_time;
    return Microseconds(av_rescale_q(frame.best_effort_timestamp,
                                     format_->streams[stream_]->time_base, kMicroseconds) -
                        start);
}

Microseconds StreamDecoder::duration() const {
    return Microseconds(std::max<std::int64_t>(0, format_->duration)); // AV_TIME_BASE is 1 µs.
}

Result<Image> PictureConverter::convert(const AVFrame& frame, Size bounds) {
    const auto source = static_cast<AVPixelFormat>(frame.format);
    const AVPixFmtDescriptor* description = av_pix_fmt_desc_get(source);
    if (description == nullptr || frame.width <= 0 || frame.height <= 0) {
        return Error(ErrorCode::UnsupportedFormat, "unknown pixel format");
    }
    const Size size = fitted({frame.width, frame.height}, bounds);
    const bool alpha = (description->flags & AV_PIX_FMT_FLAG_ALPHA) != 0;
    const AVPixelFormat target = alpha ? AV_PIX_FMT_BGRA : AV_PIX_FMT_BGR0;
    if (!scaler_ || !output_ || output_->width != size.width || output_->height != size.height ||
        width_ != frame.width || height_ != frame.height || format_ != frame.format ||
        colorSpace_ != frame.colorspace || colorRange_ != frame.color_range) {
        scaler_.reset(sws_getContext(frame.width, frame.height, source, size.width, size.height,
                                     target, SWS_BILINEAR, nullptr, nullptr, nullptr));
        output_.reset(av_frame_alloc());
        if (!scaler_ || !output_) {
            return Error(ErrorCode::UnsupportedFormat, "cannot convert the picture");
        }
        output_->width = size.width;
        output_->height = size.height;
        output_->format = target;
        if (av_frame_get_buffer(output_.get(), 0) < 0) {
            output_.reset();
            return Error(ErrorCode::Internal, "out of memory");
        }
        if ((description->flags & AV_PIX_FMT_FLAG_RGB) == 0) {
            constexpr int kHighDefinition = 720;
            const int space = frame.colorspace != AVCOL_SPC_UNSPECIFIED ? frame.colorspace
                              : frame.height >= kHighDefinition         ? AVCOL_SPC_BT709
                                                                        : AVCOL_SPC_SMPTE170M;
            const bool full = frame.color_range == AVCOL_RANGE_JPEG ||
                              source == AV_PIX_FMT_YUVJ420P || source == AV_PIX_FMT_YUVJ422P ||
                              source == AV_PIX_FMT_YUVJ444P;
            constexpr int kUnity = 1 << 16;
            sws_setColorspaceDetails(scaler_.get(), sws_getCoefficients(space), full ? 1 : 0,
                                     sws_getCoefficients(SWS_CS_DEFAULT), 1, 0, kUnity, kUnity);
        }
        width_ = frame.width;
        height_ = frame.height;
        format_ = frame.format;
        colorSpace_ = frame.colorspace;
        colorRange_ = frame.color_range;
    }
    sws_scale(scaler_.get(), frame.data, frame.linesize, 0, frame.height, output_->data,
              output_->linesize);
    return Image::fromView({output_->data[0],
                            size,
                            static_cast<std::size_t>(output_->linesize[0]),
                            alpha ? PixelFormat::BGRA : PixelFormat::BGRx,
                            {}});
}

} // namespace lcs::ffmpeg
