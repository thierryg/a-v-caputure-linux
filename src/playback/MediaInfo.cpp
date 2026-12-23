// SPDX-License-Identifier: MIT
#include "playback/MediaInfo.h"

#include "playback/StreamDecoder.h"

namespace lcs {
namespace {

std::string codecName(const AVCodecParameters& parameters) {
    const AVCodecDescriptor* descriptor = avcodec_descriptor_get(parameters.codec_id);
    if (descriptor == nullptr) {
        return {};
    }
    // The long names go on with explanations: "H.264 / AVC / MPEG-4 AVC / MPEG-4 part 10".
    std::string name = descriptor->long_name != nullptr ? descriptor->long_name : descriptor->name;
    for (const char* separator : {" / ", " ("}) {
        name = name.substr(0, name.find(separator));
    }
    if (const char* profile = avcodec_profile_name(parameters.codec_id, parameters.profile)) {
        name += std::string(" (") + profile + ")";
    }
    return name;
}

int channelsOf(const AVCodecParameters& parameters) {
#if LIBAVCODEC_VERSION_INT >= AV_VERSION_INT(59, 24, 100)
    return parameters.ch_layout.nb_channels;
#else
    return parameters.channels;
#endif
}

std::int64_t countFrames(AVFormatContext& format, int stream, const std::stop_token& stop) {
    const ffmpeg::PacketPtr packet(av_packet_alloc());
    for (unsigned i = 0; i < format.nb_streams; ++i) {
        format.streams[i]->discard =
            static_cast<int>(i) == stream ? AVDISCARD_DEFAULT : AVDISCARD_ALL;
    }
    std::int64_t count = 0;
    while (packet && av_read_frame(&format, packet.get()) >= 0) {
        count += packet->stream_index == stream ? 1 : 0;
        av_packet_unref(packet.get());
        if (stop.stop_requested()) {
            return 0;
        }
    }
    return count;
}

} // namespace

Result<VideoInfo> readVideoInfo(const std::filesystem::path& file, const std::stop_token& stop) {
    ffmpeg::installLogBridge();
    AVFormatContext* raw = nullptr;
    int result = avformat_open_input(&raw, ("file:" + file.string()).c_str(), nullptr, nullptr);
    const ffmpeg::FormatContextPtr format(raw);
    if (result >= 0) {
        result = avformat_find_stream_info(raw, nullptr);
    }
    if (result < 0) {
        return ffmpeg::makeError(ErrorCode::UnsupportedFormat, "cannot read the media file",
                                 result);
    }
    const int video = av_find_best_stream(raw, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
    if (video < 0) {
        return Error(ErrorCode::SourceUnavailable, "the file has no video stream");
    }
    AVStream* stream = raw->streams[video];
    const AVCodecParameters& parameters = *stream->codecpar;
    VideoInfo info;
    info.container = raw->iformat->long_name != nullptr ? raw->iformat->long_name : "";
    info.codec = codecName(parameters);
    info.size = {parameters.width, parameters.height};
    if (const auto* pixels = av_pix_fmt_desc_get(static_cast<AVPixelFormat>(parameters.format))) {
        info.pixelFormat = pixels->name;
        info.bitsPerChannel = pixels->comp[0].depth;
    }
    if (parameters.color_space != AVCOL_SPC_UNSPECIFIED) {
        const char* space = av_color_space_name(parameters.color_space);
        info.colorSpace = space != nullptr ? space : "";
    }
    const AVRational rate = av_guess_frame_rate(raw, stream, nullptr);
    info.framesPerSecond = rate.den > 0 ? av_q2d(rate) : 0;
    info.duration = std::chrono::milliseconds(raw->duration > 0 ? raw->duration / 1000 : 0);
    info.bitRate = raw->bit_rate;
    const int audio = av_find_best_stream(raw, AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
    if (audio >= 0) {
        const AVCodecParameters& sound = *raw->streams[audio]->codecpar;
        info.audio = VideoInfo::Audio{codecName(sound), sound.sample_rate, channelsOf(sound)};
    }
    info.frames = stream->nb_frames > 0 ? stream->nb_frames : countFrames(*raw, video, stop);
    return info;
}

} // namespace lcs
