// SPDX-License-Identifier: MIT
#include "core/Logger.h"
#include "core/ProjectInfo.h"
#include "encoding/video/EncoderSelector.h"
#include "encoding/video/Ffmpeg.h"
#include "encoding/video/MediaWriter.h"

#include <atomic>
#include <mutex>

namespace lcs {
namespace {

using namespace ffmpeg;

struct FormatDeleter {
    void operator()(AVFormatContext* context) const noexcept {
        if (context->pb) {
            avio_closep(&context->pb);
        }
        avformat_free_context(context);
    }
};

const char* muxerName(Container container) {
    switch (container) {
    case Container::Mp4:
        return "mp4";
    case Container::Mkv:
        return "matroska";
    case Container::WebM:
        return "webm";
    case Container::Mov:
        return "mov";
    }
    return "mp4";
}

class FfmpegMediaWriter final : public IMediaWriter {
public:
    Result<EncoderSelection> open(const MediaWriterConfig& config) override {
        if (const Status valid = config.options.validate(); !valid) {
            return valid.error();
        }
        const Size output = outputSizeFor(config.options, config.sourceSize);
        if (output.empty()) {
            return Error(ErrorCode::InvalidArgument, "the video would have an empty frame");
        }
        auto selection =
            EncoderSelector(ffmpegEncoderProbe(), detectGraphics()).select(config.options, output);
        if (!selection) {
            return selection;
        }

        AVFormatContext* format = nullptr;
        int result = avformat_alloc_output_context2(
            &format, nullptr, muxerName(config.options.container), config.path.c_str());
        if (result < 0) {
            return makeError(ErrorCode::EncoderInitFailed, "cannot create the muxer", result);
        }
        format_.reset(format);
        const bool globalHeader = (format->oformat->flags & AVFMT_GLOBALHEADER) != 0;

        if (const Status status = video_.open(selection->name, selection->technology,
                                              config.options, output, globalHeader);
            !status) {
            return status.error();
        }
        if (const Status status = addStream(video_.context(), videoStream_); !status) {
            return status.error();
        }
        videoStream_->avg_frame_rate = {config.options.framesPerSecond, 1};
        hasAudio_ = config.withAudio;
        if (hasAudio_) {
            if (const Status status = audio_.open(config.options, globalHeader); !status) {
                return status.error();
            }
            if (const Status status = addStream(audio_.context(), audioStream_); !status) {
                return status.error();
            }
        }
        av_dict_set(&format->metadata, "encoding_tool", project::kName, 0);

        result = avio_open(&format->pb, config.path.c_str(), AVIO_FLAG_WRITE);
        if (result < 0) {
            return makeError(ErrorCode::InvalidDestination, "cannot open the output file", result);
        }
        AVDictionary* options = nullptr;
        if (config.options.fastStart && (config.options.container == Container::Mp4 ||
                                         config.options.container == Container::Mov)) {
            av_dict_set(&options, "movflags", "+faststart", 0);
        }
        result = avformat_write_header(format, &options);
        av_dict_free(&options);
        if (result < 0) {
            return makeError(ErrorCode::EncoderInitFailed, "cannot write the file header", result);
        }
        headerWritten_ = true;
        return selection;
    }

    Status writeVideo(const FrameView* frame, std::int64_t frameIndex) override {
        return video_.encode(frame, frameIndex, sinkFor(video_.context(), *videoStream_));
    }

    Status writeAudio(std::span<const float> interleaved) override {
        if (!hasAudio_) {
            return Error(ErrorCode::InvalidState, "the file has no audio track");
        }
        return audio_.encode(interleaved, sinkFor(audio_.context(), *audioStream_));
    }

    Status finish() override {
        if (!headerWritten_ || finished_) {
            return Error(ErrorCode::InvalidState, "the media file is not open");
        }
        finished_ = true;
        // Keep the first error but always write the index, so that a partially
        // failed recording remains playable.
        Status outcome = video_.flush(sinkFor(video_.context(), *videoStream_));
        if (hasAudio_) {
            const Status audio = audio_.flush(sinkFor(audio_.context(), *audioStream_));
            if (outcome) {
                outcome = audio;
            }
        }
        const std::lock_guard lock(muxMutex_);
        if (const int result = av_write_trailer(format_.get()); result < 0 && outcome) {
            outcome = makeError(ErrorCode::EncodingFailed, "cannot finalize the file", result);
        }
        if (const int result = avio_closep(&format_->pb); result < 0 && outcome) {
            outcome = makeError(ErrorCode::EncodingFailed, "cannot close the file", result);
        }
        return outcome;
    }

    std::uint64_t bytesWritten() const override { return bytes_.load(std::memory_order_relaxed); }

private:
    Status addStream(const AVCodecContext& codec, AVStream*& stream) {
        stream = avformat_new_stream(format_.get(), nullptr);
        if (!stream) {
            return Error(ErrorCode::EncoderInitFailed, "cannot add a stream to the container");
        }
        stream->time_base = codec.time_base;
        if (const int result = avcodec_parameters_from_context(stream->codecpar, &codec);
            result < 0) {
            return makeError(ErrorCode::EncoderInitFailed, "cannot export codec parameters",
                             result);
        }
        return {};
    }

    /// Rescales timestamps and serializes access to the muxer.
    PacketSink sinkFor(const AVCodecContext& codec, const AVStream& stream) {
        return [this, &codec, &stream](AVPacket& packet) -> Status {
            if (packet.duration == 0 && codec.codec_type == AVMEDIA_TYPE_VIDEO) {
                packet.duration = 1;
            }
            av_packet_rescale_ts(&packet, codec.time_base, stream.time_base);
            packet.stream_index = stream.index;
            const std::lock_guard lock(muxMutex_);
            bytes_.fetch_add(static_cast<std::uint64_t>(packet.size), std::memory_order_relaxed);
            if (const int result = av_interleaved_write_frame(format_.get(), &packet); result < 0) {
                return makeError(ErrorCode::EncodingFailed, "cannot write to the file", result);
            }
            return {};
        };
    }

    std::unique_ptr<AVFormatContext, FormatDeleter> format_;
    VideoEncoder video_;
    AudioEncoder audio_;
    AVStream* videoStream_ = nullptr; ///< Owned by format_.
    AVStream* audioStream_ = nullptr; ///< Owned by format_.
    std::mutex muxMutex_;
    std::atomic<std::uint64_t> bytes_{0};
    bool hasAudio_ = false;
    bool headerWritten_ = false;
    bool finished_ = false;
};

} // namespace

std::unique_ptr<IMediaWriter> createFfmpegMediaWriter() {
    return std::make_unique<FfmpegMediaWriter>();
}

} // namespace lcs
