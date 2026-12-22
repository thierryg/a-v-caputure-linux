// SPDX-License-Identifier: MIT
#include "application/ScreenshotService.h"

#include "core/Logger.h"
#include "encoding/image/ImageEncoder.h"

namespace lcs {

Result<Image> ScreenshotService::capture(const ImageCaptureRequest& request, std::stop_token stop) {
    const Feature feature = imageFeature(request.target.kind);
    if (!backend_.capabilities().supports(feature)) {
        return Error(ErrorCode::UnsupportedFeature, std::string(toString(feature)) +
                                                        " is not available with the " +
                                                        backend_.name() + " backend");
    }
    auto image = backend_.createImageCapture()->capture(request, std::move(stop));
    if (image) {
        logInfo("application.screenshot", "frame captured",
                {{"backend", backend_.name()},
                 {"target", std::string(toString(request.target.kind))},
                 {"size", std::to_string(image->size().width) + "x" +
                              std::to_string(image->size().height)}});
    }
    return image;
}

Result<std::filesystem::path> ScreenshotService::save(const Image& image,
                                                      const ImageEncodingOptions& options,
                                                      const OutputPolicy& policy,
                                                      const FilenameContext& context) {
    const auto path = policy.resolve(context, extensionOf(options.format));
    if (!path) {
        return path.error();
    }
    const auto bytes = encodeImage(image, options);
    if (!bytes) {
        return bytes.error();
    }
    auto file = PendingFile::create(*path);
    if (!file) {
        return file.error();
    }
    if (const Status written = file->write(bytes->data(), bytes->size()); !written) {
        return written.error();
    }
    if (const Status published = file->commit(policy.mayOverwrite()); !published) {
        return published.error();
    }
    logInfo("application.screenshot", "image stored",
            {{"format", std::string(toString(options.format))},
             {"bytes", std::to_string(bytes->size())}});
    return *path;
}

} // namespace lcs
