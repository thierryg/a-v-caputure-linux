// SPDX-License-Identifier: MIT
#include "application/OutputPolicy.h"

namespace lcs {

Result<std::filesystem::path> OutputPolicy::resolve(const FilenameContext& context,
                                                    std::string_view extension) const {
    std::error_code ec;
    if (explicitPath) {
        const auto path = std::filesystem::absolute(*explicitPath, ec);
        if (ec || !path.has_filename()) {
            return Error(ErrorCode::InvalidDestination, "the output path is not a file name");
        }
        if (const Status ready = prepareDirectory(path.parent_path(), minimumFreeBytes); !ready) {
            return ready.error();
        }
        const auto status = std::filesystem::symlink_status(path, ec);
        if (std::filesystem::exists(status)) {
            if (std::filesystem::is_directory(path, ec)) {
                return Error(ErrorCode::InvalidDestination, "the output path is a directory");
            }
            if (!overwrite) {
                return Error(ErrorCode::DestinationExists,
                             "'" + path.string() + "' already exists");
            }
        }
        return path;
    }
    if (const Status valid = validateFilenamePattern(filenamePattern); !valid) {
        return valid.error();
    }
    if (const Status ready = prepareDirectory(directory, minimumFreeBytes); !ready) {
        return ready.error();
    }
    std::string name = expandFilename(filenamePattern, context);
    name.append(".").append(extension);
    return uniquePath(directory / name);
}

} // namespace lcs
