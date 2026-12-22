// SPDX-License-Identifier: MIT
/// \file Ffmpeg.h
/// \brief RAII adapters over libav* shared by the encoder classes. Private to encoding/video.
#pragma once

#include "core/Handle.h"
#include "core/Result.h"
#include "domain/Image.h"
#include "domain/MediaFormats.h"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/audio_fifo.h>
#include <libavutil/channel_layout.h>
#include <libavutil/hwcontext.h>
#include <libavutil/imgutils.h>
#include <libavutil/opt.h>
#include <libavutil/pixdesc.h>
#include <libswresample/swresample.h>
#include <libswscale/swscale.h>
}

#include <functional>
#include <span>
#include <string>

namespace lcs::ffmpeg {

using CodecContextPtr = CPtrPtrHandle<AVCodecContext, avcodec_free_context>;
using FramePtr = CPtrPtrHandle<AVFrame, av_frame_free>;
using PacketPtr = CPtrPtrHandle<AVPacket, av_packet_free>;
using BufferPtr = CPtrPtrHandle<AVBufferRef, av_buffer_unref>;
using ResamplerPtr = CPtrPtrHandle<SwrContext, swr_free>;
using ScalerPtr = CHandle<SwsContext, sws_freeContext>;
using AudioFifoPtr = CHandle<AVAudioFifo, av_audio_fifo_free>;

/// Receives each encoded packet, expressed in the encoder time base.
using PacketSink = std::function<Status(AVPacket&)>;

/// Translates an AVERROR into the application error model.
[[nodiscard]] Error makeError(ErrorCode fallback, const std::string& what, int averror);

/// Redirects libav logging to lcs::Logger once per process.
void installLogBridge();

/// Sends \p frame (nullptr flushes) and forwards every available packet.
[[nodiscard]] Status encodeAndDrain(AVCodecContext& codec, const AVFrame* frame, AVPacket& packet,
                                    const PacketSink& sink);

/// Color conversion, scaling, optional GPU upload, and video encoding.
class VideoEncoder {
public:
    /// \param globalHeader true if the container stores codec headers out of band.
    [[nodiscard]] Status open(const std::string& encoderName, HardwareMode technology,
                              const VideoEncodingOptions& options, Size outputSize,
                              bool globalHeader);
    [[nodiscard]] Status encode(const FrameView* frame, std::int64_t index, const PacketSink& sink);
    [[nodiscard]] Status flush(const PacketSink& sink);
    [[nodiscard]] const AVCodecContext& context() const { return *codec_; }

private:
    [[nodiscard]] Status configureDevice(HardwareMode technology, const std::string& gpu,
                                         Size size);
    [[nodiscard]] Status configureSurfaces(AVPixelFormat format, Size size);
    void configureRateControl(const std::string& encoder, const VideoEncodingOptions& options);
    void configurePreset(const std::string& encoder, const VideoEncodingOptions& options);
    void setOption(const char* key, const std::string& value);
    [[nodiscard]] Status convert(const FrameView& frame);

    CodecContextPtr codec_;
    BufferPtr device_;
    FramePtr software_;
    PacketPtr packet_;
    ScalerPtr scaler_;
    FrameView scalerInput_; ///< Geometry the scaler was built for (data is unused).
    Rect placement_;        ///< Letterboxed destination inside the output frame.
    ColorSpace colorSpace_ = ColorSpace::Bt709;
    ColorRange colorRange_ = ColorRange::Limited;
    bool hasContent_ = false;
};

/// Sample format conversion, framing, and audio encoding.
class AudioEncoder {
public:
    [[nodiscard]] Status open(const VideoEncodingOptions& options, bool globalHeader);
    [[nodiscard]] Status encode(std::span<const float> interleaved, const PacketSink& sink);
    [[nodiscard]] Status flush(const PacketSink& sink);
    [[nodiscard]] const AVCodecContext& context() const { return *codec_; }

private:
    [[nodiscard]] Status drainFifo(bool includePartialFrame, const PacketSink& sink);

    CodecContextPtr codec_;
    ResamplerPtr resampler_;
    AudioFifoPtr fifo_;
    PacketPtr packet_;
    int channels_ = 2;
    int frameSamples_ = 1024;
    std::int64_t nextPts_ = 0;
};

} // namespace lcs::ffmpeg
