// SPDX-License-Identifier: MIT
#include "core/Logger.h"
#include "encoding/video/Ffmpeg.h"

#include <array>
#include <mutex>

namespace lcs::ffmpeg {
namespace {

void bridgeLog(void* source, int level, const char* format, va_list arguments) {
    // libav's INFO output is chatty statistics; anything milder than a warning is DEBUG here.
    const LogLevel mapped = level <= AV_LOG_WARNING ? LogLevel::Debug : LogLevel::Trace;
    if (level > AV_LOG_DEBUG || !Logger::instance().enabled(mapped)) {
        return;
    }
    std::array<char, 1024> line{};
    int prefix = 0;
    av_log_format_line2(source, level, format, arguments, line.data(), line.size(), &prefix);
    std::string text(line.data());
    while (!text.empty() && text.back() == '\n') {
        text.pop_back();
    }
    if (!text.empty()) {
        Logger::instance().log(mapped, "libav", std::move(text));
    }
}

} // namespace

Error makeError(ErrorCode fallback, const std::string& what, int averror) {
    std::array<char, AV_ERROR_MAX_STRING_SIZE> text{};
    av_strerror(averror, text.data(), text.size());
    const ErrorCode code = averror == AVERROR(ENOSPC)   ? ErrorCode::InsufficientDiskSpace
                           : averror == AVERROR(EACCES) ? ErrorCode::PermissionDenied
                                                        : fallback;
    return {code, what + ": " + text.data()};
}

void installLogBridge() {
    static std::once_flag once;
    std::call_once(once, [] { av_log_set_callback(bridgeLog); });
}

Status encodeAndDrain(AVCodecContext& codec, const AVFrame* frame, AVPacket& packet,
                      const PacketSink& sink) {
    if (const int sent = avcodec_send_frame(&codec, frame); sent < 0) {
        return makeError(ErrorCode::EncodingFailed, "the encoder rejected a frame", sent);
    }
    for (;;) {
        const int received = avcodec_receive_packet(&codec, &packet);
        if (received == AVERROR(EAGAIN) || received == AVERROR_EOF) {
            return {};
        }
        if (received < 0) {
            return makeError(ErrorCode::EncodingFailed, "encoding failed", received);
        }
        const Status status = sink(packet);
        av_packet_unref(&packet);
        if (!status) {
            return status;
        }
    }
}

} // namespace lcs::ffmpeg
