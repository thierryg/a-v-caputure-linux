// SPDX-License-Identifier: MIT
/// \file ScreenshotService.h
/// \brief Still-image use case: capture one frame, encode it, store it.
#pragma once

#include "application/OutputPolicy.h"
#include "capture/interfaces/CaptureBackend.h"
#include "domain/MediaFormats.h"

namespace lcs {

class ScreenshotService {
public:
    explicit ScreenshotService(ICaptureBackend& backend) : backend_(backend) {}

    /// Captures one frame. Blocking; call it on a worker thread.
    [[nodiscard]] Result<Image> capture(const ImageCaptureRequest& request, std::stop_token stop);

    /// Encodes and atomically stores \p image. \return the final path.
    [[nodiscard]] static Result<std::filesystem::path> save(const Image& image,
                                                            const ImageEncodingOptions& options,
                                                            const OutputPolicy& policy,
                                                            const FilenameContext& context);

private:
    ICaptureBackend& backend_;
};

} // namespace lcs
