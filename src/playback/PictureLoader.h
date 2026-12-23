// SPDX-License-Identifier: MIT
/// \file PictureLoader.h
/// \brief Reads back the files that the program writes.
#pragma once

#include "core/Result.h"
#include "domain/Image.h"

#include <filesystem>

namespace lcs {

/// Decodes an image file, or the first picture of a video. The result fits in \p bounds and
/// is never enlarged; empty bounds keep the original size. Safe to call from any thread.
[[nodiscard]] Result<Image> loadPicture(const std::filesystem::path& file, Size bounds = {});

} // namespace lcs
