// SPDX-License-Identifier: MIT
#include "core/Logger.h"
#include "encoding/video/EncoderSelector.h"
#include "encoding/video/Ffmpeg.h"
#include "encoding/video/GpuDetector.h"

#include <algorithm>
#include <array>
#include <filesystem>
#include <iterator>

namespace lcs::ffmpeg {
namespace {

constexpr int kVaapiSurfacePool = 20;
constexpr int kMaxH26xQuality = 51;
constexpr std::array<std::string_view, 9> kPresets{
    "ultrafast", "superfast", "veryfast", "faster", "fast", "medium", "slow", "slower", "veryslow"};

/// Position of an x264-style preset between 0 (fastest) and 8 (slowest).
int presetIndex(std::string_view preset) {
    const auto it = std::find(kPresets.begin(), kPresets.end(), preset);
    constexpr int kVeryFast = 2;
    return it == kPresets.end() ? kVeryFast : static_cast<int>(it - kPresets.begin());
}

bool endsWith(std::string_view text, std::string_view suffix) {
    return text.ends_with(suffix);
}

AVPixelFormat inputFormat(PixelFormat format) {
    // Alpha is ignored for video, so the "x" variants avoid a needless blend path.
    return isBgr(format) ? AV_PIX_FMT_BGR0 : AV_PIX_FMT_RGB0;
}

AVPixelFormat softwareFormat(HardwareMode technology, ChromaSubsampling chroma) {
    if (technology == HardwareMode::Jetson || technology == HardwareMode::OpenMax) {
        return AV_PIX_FMT_YUV420P;
    }
    if (technology != HardwareMode::SoftwareOnly) {
        return AV_PIX_FMT_NV12;
    }
    switch (chroma) {
    case ChromaSubsampling::Yuv420:
        return AV_PIX_FMT_YUV420P;
    case ChromaSubsampling::Yuv422:
        return AV_PIX_FMT_YUV422P;
    case ChromaSubsampling::Yuv444:
        return AV_PIX_FMT_YUV444P;
    }
    return AV_PIX_FMT_YUV420P;
}

/// Largest even-aligned rectangle with the aspect ratio of \p source, centered in \p output.
Rect letterbox(Size source, Size output) {
    const std::int64_t byWidth = std::int64_t{source.height} * output.width / source.width;
    Size fitted =
        byWidth <= output.height
            ? Size{output.width, static_cast<int>(byWidth)}
            : Size{static_cast<int>(std::int64_t{source.width} * output.height / source.height),
                   output.height};
    // Absorb the one-pixel rounding caused by even output dimensions.
    if (output.width - fitted.width <= 2)
        fitted.width = output.width;
    if (output.height - fitted.height <= 2)
        fitted.height = output.height;
    fitted = evenSize(fitted);
    fitted = {std::max(2, fitted.width), std::max(2, fitted.height)};
    return {((output.width - fitted.width) / 2) & ~1, ((output.height - fitted.height) / 2) & ~1,
            fitted.width, fitted.height};
}

void fillBlack(AVFrame& frame, bool fullRange) {
    std::array<ptrdiff_t, 4> strides{};
    std::copy_n(frame.linesize, strides.size(), strides.begin());
    av_image_fill_black(frame.data, strides.data(), static_cast<AVPixelFormat>(frame.format),
                        fullRange ? AVCOL_RANGE_JPEG : AVCOL_RANGE_MPEG, frame.width, frame.height);
}

} // namespace

void VideoEncoder::setOption(const char* key, const std::string& value) {
    if (const int r = av_opt_set(codec_->priv_data, key, value.c_str(), 0); r < 0) {
        logDebug("encoding.video", "encoder option not applied",
                 {{"option", key}, {"value", value}, {"encoder", codec_->codec->name}});
    }
}

void VideoEncoder::configurePreset(const std::string& encoder,
                                   const VideoEncodingOptions& options) {
    const int index = presetIndex(options.preset);
    if (encoder == "libx264" || encoder == "libx265" || endsWith(encoder, "_qsv")) {
        setOption("preset", options.preset);
    } else if (endsWith(encoder, "_nvenc")) {
        setOption("preset", "p" + std::to_string(std::clamp(index, 1, 7)));
    } else if (endsWith(encoder, "_amf")) {
        setOption("quality", index <= 2 ? "speed" : index <= 5 ? "balanced" : "quality");
    } else if (encoder.starts_with("libvpx")) {
        setOption("deadline", "realtime");
        setOption("cpu-used", std::to_string(8 - index));
        if (encoder == "libvpx-vp9") {
            setOption("row-mt", "1");
            setOption("tile-columns", "2");
        }
    } else if (encoder == "libaom-av1") {
        setOption("usage", "realtime");
        setOption("cpu-used", std::to_string(std::clamp(10 - index, 5, 8)));
        setOption("row-mt", "1");
    } else if (encoder == "libsvtav1") {
        setOption("preset", std::to_string(12 - index));
    }
    if (!options.profile.empty()) {
        setOption("profile", options.profile);
    }
}

void VideoEncoder::configureRateControl(const std::string& encoder,
                                        const VideoEncodingOptions& options) {
    const bool vaapi = endsWith(encoder, "_vaapi");
    const bool nvenc = endsWith(encoder, "_nvenc");
    const bool bitrateOnly = endsWith(encoder, "_v4l2m2m") || endsWith(encoder, "_nvmpi") ||
                             endsWith(encoder, "_omx") || encoder == "libopenh264";
    const bool h26x =
        options.videoCodec == VideoCodec::H264 || options.videoCodec == VideoCodec::Hevc;
    if (options.rateControl == RateControl::ConstantQuality) {
        const int quality = h26x ? std::min(options.quality, kMaxH26xQuality) : options.quality;
        const std::string text = std::to_string(quality);
        codec_->bit_rate = 0;
        if (vaapi) {
            setOption("rc_mode", "CQP");
            // VP9 and AV1 quantizers span 0–255 in VA-API.
            codec_->global_quality = h26x ? std::max(1, quality) : std::max(1, quality * 4);
        } else if (nvenc) {
            setOption("rc", "vbr");
            setOption("cq", text);
        } else if (endsWith(encoder, "_qsv")) {
            codec_->global_quality = std::max(1, quality);
        } else if (endsWith(encoder, "_amf")) {
            setOption("rc", "cqp");
            // AV1 quantizers span 0–255.
            const std::string qp = h26x ? text : std::to_string(quality * 4);
            setOption("qp_i", qp);
            setOption("qp_p", qp);
        } else if (endsWith(encoder, "_vulkan")) {
            setOption("rc_mode", "cqp");
            setOption("qp", h26x ? text : std::to_string(quality * 4));
        } else if (endsWith(encoder, "_rkmpp")) {
            setOption("rc_mode", "CQP");
            setOption("qp_init", text);
        } else if (bitrateOnly) { // No constant quality.
            codec_->bit_rate = std::int64_t{options.videoBitrateKbps} * 1000;
        } else {
            setOption("crf", text);
            if (encoder == "libvpx") {
                codec_->bit_rate = std::int64_t{options.videoBitrateKbps} * 1000; // Upper bound.
            }
        }
        return;
    }
    const std::int64_t bitrate = std::int64_t{options.videoBitrateKbps} * 1000;
    const bool constant = options.rateControl == RateControl::ConstantBitrate;
    codec_->bit_rate = bitrate;
    codec_->rc_max_rate = constant ? bitrate : bitrate * 3 / 2;
    codec_->rc_buffer_size = static_cast<int>(std::min<std::int64_t>(bitrate * 2, INT32_MAX));
    if (constant) {
        codec_->rc_min_rate = bitrate;
        if (encoder == "libx264") {
            setOption("nal-hrd", "cbr");
        }
    }
    if (vaapi || endsWith(encoder, "_rkmpp")) {
        setOption("rc_mode", constant ? "CBR" : "VBR");
    } else if (nvenc) {
        setOption("rc", constant ? "cbr" : "vbr");
    } else if (endsWith(encoder, "_amf")) {
        setOption("rc", constant ? "cbr" : "vbr_peak");
    } else if (endsWith(encoder, "_vulkan")) {
        setOption("rc_mode", constant ? "cbr" : "vbr");
    }
}

Status VideoEncoder::configureDevice(HardwareMode technology, const std::string& gpu, Size size) {
    const auto inventory = detectGraphics();
    if (technology == HardwareMode::Nvenc) {
        // main() makes CUDA number the cards by PCI address, which is the order of the detector.
        if (inventory.find(gpu)) {
            const auto cards = gpusFor(technology, inventory, {});
            std::vector<std::string> ids;
            std::ranges::transform(cards, std::back_inserter(ids), &GpuDevice::id);
            std::ranges::sort(ids);
            setOption("gpu", std::to_string(std::ranges::find(ids, gpu) - ids.begin()));
        }
        return {};
    }
    if (technology != HardwareMode::VaApi && technology != HardwareMode::Vulkan &&
        technology != HardwareMode::QuickSync) {
        return {}; // The library finds its only device itself.
    }
    std::vector<std::string> nodes;
    for (const auto& device : gpusFor(technology, inventory, gpu)) {
        nodes.push_back(device.renderNode.string());
    }
    if (!inventory.known) {
        std::error_code ec;
        for (const auto& entry : std::filesystem::directory_iterator("/dev/dri", ec)) {
            if (entry.path().filename().string().starts_with("renderD"))
                nodes.push_back(entry.path().string());
        }
        std::ranges::sort(nodes);
    }
    int result = AVERROR(ENODEV);
    for (const auto& node : nodes) {
        AVBufferRef* device = nullptr;
        if (technology == HardwareMode::VaApi) {
            result =
                av_hwdevice_ctx_create(&device, AV_HWDEVICE_TYPE_VAAPI, node.c_str(), nullptr, 0);
        } else if (technology == HardwareMode::QuickSync) {
            AVDictionary* options = nullptr;
            av_dict_set(&options, "child_device", node.c_str(), 0);
            result = av_hwdevice_ctx_create(&device, AV_HWDEVICE_TYPE_QSV, "auto", options, 0);
            av_dict_free(&options);
        } else { // Vulkan numbers its devices freely; the DRM node identifies the right one.
            AVBufferRef* drm = nullptr;
            result = av_hwdevice_ctx_create(&drm, AV_HWDEVICE_TYPE_DRM, node.c_str(), nullptr, 0);
            if (result >= 0)
                result = av_hwdevice_ctx_create_derived(&device, AV_HWDEVICE_TYPE_VULKAN, drm, 0);
            av_buffer_unref(&drm);
        }
        if (result >= 0) {
            logDebug("encoding.video", "GPU opened",
                     {{"node", node}, {"technology", std::string(toString(technology))}});
            device_.reset(device);
            break;
        }
    }
    if (result < 0) {
        return makeError(ErrorCode::EncoderInitFailed,
                         "no " + std::string(toString(technology)) + " device could be opened",
                         result);
    }
    if (technology == HardwareMode::QuickSync) { // Copies frames itself.
        codec_->hw_device_ctx = av_buffer_ref(device_.get());
        return {};
    }
    return configureSurfaces(
        technology == HardwareMode::VaApi ? AV_PIX_FMT_VAAPI : AV_PIX_FMT_VULKAN, size);
}

Status VideoEncoder::configureSurfaces(AVPixelFormat format, Size size) {
    BufferPtr frames(av_hwframe_ctx_alloc(device_.get()));
    if (!frames) {
        return Error(ErrorCode::EncoderInitFailed, "cannot allocate a GPU frame pool");
    }
    auto* pool = reinterpret_cast<AVHWFramesContext*>(frames->data);
    pool->format = format;
    pool->sw_format = AV_PIX_FMT_NV12;
    pool->width = size.width;
    pool->height = size.height;
    // VA-API has fixed pools; Vulkan allocates images on demand.
    pool->initial_pool_size = format == AV_PIX_FMT_VAAPI ? kVaapiSurfacePool : 0;
    if (const int result = av_hwframe_ctx_init(frames.get()); result < 0) {
        return makeError(ErrorCode::EncoderInitFailed, "cannot create GPU surfaces", result);
    }
    codec_->pix_fmt = format;
    codec_->hw_frames_ctx = frames.release();
    return {};
}

Status VideoEncoder::open(const std::string& encoderName, HardwareMode technology,
                          const VideoEncodingOptions& options, Size outputSize, bool globalHeader) {
    installLogBridge();
    const AVCodec* encoder = avcodec_find_encoder_by_name(encoderName.c_str());
    if (!encoder) {
        return Error(ErrorCode::UnsupportedCodec,
                     "FFmpeg was built without the " + encoderName + " encoder");
    }
    codec_.reset(avcodec_alloc_context3(encoder));
    software_.reset(av_frame_alloc());
    packet_.reset(av_packet_alloc());
    if (!codec_ || !software_ || !packet_) {
        return Error(ErrorCode::EncoderInitFailed, "out of memory while creating the encoder");
    }
    // RFC 6386 defines VP8 as BT.601; players ignore any other declaration.
    colorSpace_ = options.videoCodec == VideoCodec::Vp8 ? ColorSpace::Bt601 : options.colorSpace;
    colorRange_ = options.colorRange;
    const AVPixelFormat pixelFormat = softwareFormat(technology, options.pixelFormat);

    codec_->width = outputSize.width;
    codec_->height = outputSize.height;
    codec_->time_base = {1, options.framesPerSecond};
    codec_->framerate = {options.framesPerSecond, 1};
    codec_->pix_fmt = pixelFormat;
    codec_->gop_size = options.effectiveGop();
    codec_->max_b_frames = 0; // Lower latency and memory; negligible loss on screen content.
    codec_->thread_count = options.threads;
    codec_->color_range = colorRange_ == ColorRange::Full ? AVCOL_RANGE_JPEG : AVCOL_RANGE_MPEG;
    const bool bt709 = colorSpace_ == ColorSpace::Bt709;
    codec_->colorspace = bt709 ? AVCOL_SPC_BT709 : AVCOL_SPC_SMPTE170M;
    codec_->color_primaries = bt709 ? AVCOL_PRI_BT709 : AVCOL_PRI_SMPTE170M;
    codec_->color_trc = bt709 ? AVCOL_TRC_BT709 : AVCOL_TRC_SMPTE170M;
    if (globalHeader) {
        codec_->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
    }
    if (options.videoCodec == VideoCodec::Hevc) {
        codec_->codec_tag = MKTAG('h', 'v', 'c', '1'); // Required by QuickTime-based players.
    }
    configurePreset(encoderName, options);
    configureRateControl(encoderName, options);
    if (const Status status = configureDevice(technology, options.gpu, outputSize); !status) {
        return status;
    }
    if (const int result = avcodec_open2(codec_.get(), encoder, nullptr); result < 0) {
        return makeError(ErrorCode::EncoderInitFailed, "cannot open " + encoderName, result);
    }

    software_->format = pixelFormat;
    software_->width = outputSize.width;
    software_->height = outputSize.height;
    software_->color_range = codec_->color_range;
    software_->colorspace = codec_->colorspace;
    if (const int result = av_frame_get_buffer(software_.get(), 0); result < 0) {
        return makeError(ErrorCode::EncoderInitFailed, "cannot allocate a video frame", result);
    }
    fillBlack(*software_, colorRange_ == ColorRange::Full);
    return {};
}

Status VideoEncoder::convert(const FrameView& frame) {
    // The encoder may still reference the previous buffers.
    if (const int result = av_frame_make_writable(software_.get()); result < 0) {
        return makeError(ErrorCode::EncodingFailed, "cannot obtain a writable frame", result);
    }
    if (!scaler_ || frame.size != scalerInput_.size || frame.format != scalerInput_.format) {
        placement_ = letterbox(frame.size, {software_->width, software_->height});
        const bool scaling = placement_.size() != frame.size;
        scaler_.reset(sws_getContext(
            frame.size.width, frame.size.height, inputFormat(frame.format), placement_.width,
            placement_.height, static_cast<AVPixelFormat>(software_->format),
            scaling ? SWS_BICUBIC : SWS_BILINEAR, nullptr, nullptr, nullptr));
        if (!scaler_) {
            return Error(ErrorCode::EncodingFailed, "libswscale rejected the frame geometry");
        }
        const int* matrix =
            sws_getCoefficients(colorSpace_ == ColorSpace::Bt709 ? SWS_CS_ITU709 : SWS_CS_ITU601);
        constexpr int kUnity = 1 << 16;
        sws_setColorspaceDetails(scaler_.get(), matrix, 1, matrix,
                                 colorRange_ == ColorRange::Full ? 1 : 0, 0, kUnity, kUnity);
        scalerInput_ = frame;
        scalerInput_.data = nullptr;
        fillBlack(*software_, colorRange_ == ColorRange::Full);
    }
    const auto* layout = av_pix_fmt_desc_get(static_cast<AVPixelFormat>(software_->format));
    std::array<std::uint8_t*, 4> planes{};
    for (int p = 0; p < av_pix_fmt_count_planes(static_cast<AVPixelFormat>(software_->format));
         ++p) {
        const int shiftX = p == 0 ? 0 : layout->log2_chroma_w;
        const int shiftY = p == 0 ? 0 : layout->log2_chroma_h;
        const int step = layout->comp[p].step; // Two bytes for the interleaved NV12 plane.
        planes[static_cast<std::size_t>(p)] = software_->data[p] +
                                              (placement_.y >> shiftY) * software_->linesize[p] +
                                              (placement_.x >> shiftX) * step;
    }
    const std::array<const std::uint8_t*, 4> source{frame.data, nullptr, nullptr, nullptr};
    const std::array<int, 4> sourceStride{static_cast<int>(frame.stride), 0, 0, 0};
    sws_scale(scaler_.get(), source.data(), sourceStride.data(), 0, frame.size.height,
              planes.data(), software_->linesize);
    hasContent_ = true;
    return {};
}

Status VideoEncoder::encode(const FrameView* frame, std::int64_t index, const PacketSink& sink) {
    if (frame) {
        if (const Status status = convert(*frame); !status) {
            return status;
        }
    } else if (!hasContent_) {
        return Error(ErrorCode::InvalidState, "no frame to repeat");
    }
    if (!codec_->hw_frames_ctx) {
        software_->pts = index;
        return encodeAndDrain(*codec_, software_.get(), *packet_, sink);
    }
    const FramePtr surface(av_frame_alloc());
    if (!surface) {
        return Error(ErrorCode::EncodingFailed, "out of memory");
    }
    int result = av_hwframe_get_buffer(codec_->hw_frames_ctx, surface.get(), 0);
    if (result >= 0) {
        result = av_hwframe_transfer_data(surface.get(), software_.get(), 0);
    }
    if (result < 0) {
        return makeError(ErrorCode::EncodingFailed, "the upload to the GPU failed", result);
    }
    surface->pts = index;
    surface->color_range = software_->color_range;
    surface->colorspace = software_->colorspace;
    return encodeAndDrain(*codec_, surface.get(), *packet_, sink);
}

Status VideoEncoder::flush(const PacketSink& sink) {
    return encodeAndDrain(*codec_, nullptr, *packet_, sink);
}

} // namespace lcs::ffmpeg

namespace lcs {

EncoderSelector::Probe ffmpegEncoderProbe() {
    return [](const EncoderCandidate& candidate, const VideoEncodingOptions& options, Size size) {
        ffmpeg::VideoEncoder encoder;
        if (Status status = encoder.open(candidate.name, candidate.technology, options, size, true);
            !status) {
            return status;
        }
        const Image test(size, PixelFormat::BGRx);
        const FrameView view = test.view();
        // Success means output: some drivers accept frames and never return a packet.
        bool keyFrame = false;
        const auto inspect = [&keyFrame](AVPacket& packet) {
            keyFrame = keyFrame || (packet.size > 0 && (packet.flags & AV_PKT_FLAG_KEY) != 0);
            return Status{};
        };
        constexpr int kTestFrames = 3;
        for (int i = 0; i < kTestFrames; ++i) {
            if (Status status = encoder.encode(i == 0 ? &view : nullptr, i, inspect); !status) {
                return status;
            }
        }
        if (Status status = encoder.flush(inspect); !status) {
            return status;
        }
        return keyFrame
                   ? Status{}
                   : Status(Error(ErrorCode::EncoderInitFailed, "the encoder returned no video"));
    };
}

} // namespace lcs
