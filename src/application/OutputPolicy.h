// SPDX-License-Identifier: MIT
/// \file OutputPolicy.h
/// \brief Decides where a capture is stored.
#pragma once

#include "domain/OutputPath.h"

#include <functional>
#include <optional>

namespace lcs {

struct OutputPolicy {
    std::filesystem::path directory;
    std::string filenamePattern = "Capture_{date}_{time}";
    std::uint64_t minimumFreeBytes = 64ULL * 1024 * 1024;
    /// Exact file requested by the user; overrides directory and pattern.
    std::optional<std::filesystem::path> explicitPath;
    /// Only honored for explicitPath; generated names never overwrite anything.
    bool overwrite = false;

    /// Validates the destination and returns the final path for \p extension.
    [[nodiscard]] Result<std::filesystem::path> resolve(const FilenameContext& context,
                                                        std::string_view extension) const;
    [[nodiscard]] bool mayOverwrite() const { return explicitPath.has_value() && overwrite; }
};

} // namespace lcs
