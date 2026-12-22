// SPDX-License-Identifier: MIT
/// \file OutputPath.h
/// \brief File name templates, destination validation, and safe file publication.
#pragma once

#include "core/Handle.h"
#include "core/Result.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>

namespace lcs {

/// Values substituted into a file name template.
struct FilenameContext {
    std::chrono::system_clock::time_point time;
    std::string target;      ///< {target}, e.g. "region".
    std::string application; ///< {app}, window class or empty.
    int counter = 1;         ///< {n}.
};

/// Expands `{date}`, `{time}`, `{ms}`, `{target}`, `{app}`, and `{n}`.
/// Path separators and control characters in the result are replaced, so a
/// template or a hostile window class can never escape the destination directory.
[[nodiscard]] std::string expandFilename(std::string_view pattern, const FilenameContext& context);

/// \return an error if \p pattern is empty or contains an unknown placeholder.
[[nodiscard]] Status validateFilenamePattern(std::string_view pattern);

/// Expands a leading `~` and `$HOME`-style variables without invoking a shell.
[[nodiscard]] std::filesystem::path expandUserPath(std::string_view text);

/// A snap has a private $HOME for each revision, which is deleted with the snap.
/// \return \p path moved from that folder to the real home directory; unchanged outside of our
/// snap.
[[nodiscard]] std::filesystem::path leaveSnapHome(const std::filesystem::path& path);

/// Refuses the private /tmp of our snap: the user could not find the file there.
[[nodiscard]] Status checkVisibleOutsideSnap(const std::filesystem::path& directory);

/// Creates \p directory if needed and checks that it is writable and has at least
/// \p minimumFreeBytes available.
[[nodiscard]] Status prepareDirectory(const std::filesystem::path& directory,
                                      std::uint64_t minimumFreeBytes);

/// \return \p desired, or "name (2).ext", "name (3).ext"… if it already exists.
[[nodiscard]] std::filesystem::path uniquePath(const std::filesystem::path& desired);

/// Refuses a file whose content would vanish. Inside Flatpak, folders that the sandbox does not
/// share exist in memory only and are gone when the program ends.
/// \param sandboxMarker file that exists only inside a sandbox
[[nodiscard]] Status
checkPersistentStorage(int fd, const std::filesystem::path& directory,
                       const std::filesystem::path& sandboxMarker = "/.flatpak-info");

/// Output file written under a temporary name and published atomically.
///
/// The temporary file lives in the destination directory (same file system) and
/// is created with O_EXCL and mode 0600. It is deleted unless commit() succeeds.
class PendingFile {
public:
    [[nodiscard]] static Result<PendingFile> create(std::filesystem::path destination);

    PendingFile(PendingFile&& other) noexcept;
    PendingFile& operator=(PendingFile&& other) noexcept;
    PendingFile(const PendingFile&) = delete;
    PendingFile& operator=(const PendingFile&) = delete;
    ~PendingFile();

    [[nodiscard]] const std::filesystem::path& temporaryPath() const noexcept { return temporary_; }
    [[nodiscard]] const std::filesystem::path& destination() const noexcept { return destination_; }

    [[nodiscard]] Status write(const void* data, std::size_t size);

    /// Publishes the file. Without \p overwrite an existing destination is never replaced,
    /// even if it appeared after validation.
    [[nodiscard]] Status commit(bool overwrite);

private:
    PendingFile(std::filesystem::path destination, std::filesystem::path temporary, UniqueFd fd);
    void discard() noexcept;

    std::filesystem::path destination_;
    std::filesystem::path temporary_;
    UniqueFd fd_;
};

} // namespace lcs
