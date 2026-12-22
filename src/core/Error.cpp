// SPDX-License-Identifier: MIT
#include "core/Error.h"

namespace lcs {

ErrorCategory categoryOf(ErrorCode code) noexcept {
    switch (code) {
    case ErrorCode::Cancelled:
    case ErrorCode::PermissionDenied:
        return ErrorCategory::Permission;
    case ErrorCode::UnsupportedDisplay:
    case ErrorCode::UnsupportedFeature:
    case ErrorCode::PipeWireUnavailable:
    case ErrorCode::PortalUnavailable:
        return ErrorCategory::Environment;
    case ErrorCode::SourceUnavailable:
    case ErrorCode::SourceHidden:
    case ErrorCode::SourceLost:
        return ErrorCategory::Capture;
    case ErrorCode::AudioUnavailable:
    case ErrorCode::AudioDeviceLost:
        return ErrorCategory::Audio;
    case ErrorCode::EncoderInitFailed:
    case ErrorCode::UnsupportedCodec:
    case ErrorCode::UnsupportedFormat:
    case ErrorCode::EncodingFailed:
        return ErrorCategory::Encoding;
    case ErrorCode::InvalidDestination:
    case ErrorCode::DestinationExists:
    case ErrorCode::InsufficientDiskSpace:
        return ErrorCategory::Storage;
    case ErrorCode::InvalidArgument:
    case ErrorCode::InvalidState:
        return ErrorCategory::Usage;
    case ErrorCode::Timeout:
    case ErrorCode::Internal:
        return ErrorCategory::Internal;
    }
    return ErrorCategory::Internal;
}

std::string_view toString(ErrorCode code) noexcept {
    switch (code) {
    case ErrorCode::Cancelled:
        return "cancelled";
    case ErrorCode::UnsupportedDisplay:
        return "unsupported-display";
    case ErrorCode::UnsupportedFeature:
        return "unsupported-feature";
    case ErrorCode::PipeWireUnavailable:
        return "pipewire-unavailable";
    case ErrorCode::PortalUnavailable:
        return "portal-unavailable";
    case ErrorCode::PermissionDenied:
        return "permission-denied";
    case ErrorCode::SourceUnavailable:
        return "source-unavailable";
    case ErrorCode::SourceHidden:
        return "source-hidden";
    case ErrorCode::SourceLost:
        return "source-lost";
    case ErrorCode::AudioUnavailable:
        return "audio-unavailable";
    case ErrorCode::AudioDeviceLost:
        return "audio-device-lost";
    case ErrorCode::EncoderInitFailed:
        return "encoder-init-failed";
    case ErrorCode::UnsupportedCodec:
        return "unsupported-codec";
    case ErrorCode::UnsupportedFormat:
        return "unsupported-format";
    case ErrorCode::EncodingFailed:
        return "encoding-failed";
    case ErrorCode::InvalidDestination:
        return "invalid-destination";
    case ErrorCode::DestinationExists:
        return "destination-exists";
    case ErrorCode::InsufficientDiskSpace:
        return "insufficient-disk-space";
    case ErrorCode::InvalidArgument:
        return "invalid-argument";
    case ErrorCode::InvalidState:
        return "invalid-state";
    case ErrorCode::Timeout:
        return "timeout";
    case ErrorCode::Internal:
        return "internal";
    }
    return "unknown";
}

std::string_view toString(ErrorCategory category) noexcept {
    switch (category) {
    case ErrorCategory::None:
        return "none";
    case ErrorCategory::Environment:
        return "environment";
    case ErrorCategory::Permission:
        return "permission";
    case ErrorCategory::Capture:
        return "capture";
    case ErrorCategory::Audio:
        return "audio";
    case ErrorCategory::Encoding:
        return "encoding";
    case ErrorCategory::Storage:
        return "storage";
    case ErrorCategory::Usage:
        return "usage";
    case ErrorCategory::Internal:
        return "internal";
    }
    return "unknown";
}

std::string Error::describe() const {
    std::string text{toString(category())};
    text.append("/").append(toString(code_)).append(": ").append(message_);
    return text;
}

} // namespace lcs
