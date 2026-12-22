// SPDX-License-Identifier: MIT
/// \file Error.h
/// \brief Typed error model shared by every layer.
#pragma once

#include <string>
#include <string_view>
#include <utility>

namespace lcs {

/// Coarse grouping used by structured logs and by the exit status of the CLI.
enum class ErrorCategory {
    None,
    Environment,
    Permission,
    Capture,
    Audio,
    Encoding,
    Storage,
    Usage,
    Internal
};

/// Stable, machine-readable error identifiers. The GUI maps each one to a translated message.
enum class ErrorCode {
    Cancelled,             ///< The user dismissed a dialog or aborted the operation.
    UnsupportedDisplay,    ///< No usable display server was found.
    UnsupportedFeature,    ///< The active backend cannot perform the request.
    PipeWireUnavailable,   ///< The PipeWire connection failed or support is not compiled in.
    PortalUnavailable,     ///< XDG Desktop Portal is absent or lacks the interface.
    PermissionDenied,      ///< The portal or the file system refused access.
    SourceUnavailable,     ///< The requested monitor or window does not exist.
    SourceHidden,          ///< The window exists but is minimized or on another workspace.
    SourceLost,            ///< The source vanished while it was being captured.
    AudioUnavailable,      ///< The audio server or device cannot be opened.
    AudioDeviceLost,       ///< The audio device vanished during a recording.
    EncoderInitFailed,     ///< No encoder could be opened for the requested codec.
    UnsupportedCodec,      ///< The codec is unavailable or incompatible with the container.
    UnsupportedFormat,     ///< The file format is unknown or not compiled in.
    EncodingFailed,        ///< Encoding or muxing failed after initialization.
    InvalidDestination,    ///< The output path is unusable.
    DestinationExists,     ///< The output exists and overwriting was not authorized.
    InsufficientDiskSpace, ///< Free space is below the configured floor.
    InvalidArgument,       ///< A caller supplied an out-of-range value.
    InvalidState,          ///< The operation is illegal in the current state.
    Timeout,               ///< A peer did not answer in time.
    Internal               ///< Unexpected failure of a system facility.
};

/// \return the category that \p code belongs to.
[[nodiscard]] ErrorCategory categoryOf(ErrorCode code) noexcept;
[[nodiscard]] std::string_view toString(ErrorCode code) noexcept;
[[nodiscard]] std::string_view toString(ErrorCategory category) noexcept;

/// An error value: a stable code plus a developer-oriented English message.
class Error {
public:
    Error(ErrorCode code, std::string message) : code_(code), message_(std::move(message)) {}

    [[nodiscard]] ErrorCode code() const noexcept { return code_; }
    [[nodiscard]] ErrorCategory category() const noexcept { return categoryOf(code_); }
    [[nodiscard]] const std::string& message() const noexcept { return message_; }

    /// \return "category/code: message", suitable for logs.
    [[nodiscard]] std::string describe() const;

private:
    ErrorCode code_;
    std::string message_;
};

} // namespace lcs
