// SPDX-License-Identifier: MIT
/// \file DiagnosticReport.h
/// \brief Collects support information without personal data or captured content.
#pragma once

#include "audio/AudioCapture.h"
#include "capture/interfaces/CaptureBackend.h"
#include "encoding/video/GpuDetector.h"
#include "encoding/video/MediaWriter.h"
#include "platform/Environment.h"

#include <QString>
#include <stop_token>

namespace lcs {

struct EncoderReport {
    VideoCodec codec;
    std::vector<EncoderAttempt> attempts;
};

/// Graphics hardware and the hardware encoders that really work on it.
struct HardwareReport {
    GraphicsInventory graphics;
    std::vector<EncoderReport> encoders; ///< Hardware candidates only.

    /// First usable hardware encoder for \p codec, or nullptr.
    [[nodiscard]] const EncoderAttempt* encoderFor(VideoCodec codec) const;
};

/// Tests every candidate encoder. Takes about a second; call it on a worker thread.
[[nodiscard]] std::vector<EncoderReport> probeEncoders();

/// Finds the GPUs and tests their encoders. Runs at each start of the program, on a worker
/// thread; \p stop is checked between two tests.
[[nodiscard]] HardwareReport detectHardware(const std::stop_token& stop);

/// Renders the report as Markdown. Window titles, file names, the user name, the
/// host name, and audio device names are deliberately absent.
/// \param backend may be nullptr when no backend is usable.
[[nodiscard]] QString buildDiagnosticReport(const Environment& environment,
                                            ICaptureBackend* backend, IAudioBackend* audio,
                                            const std::vector<EncoderReport>& encoders);

} // namespace lcs
