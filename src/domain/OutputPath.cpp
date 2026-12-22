// SPDX-License-Identifier: MIT
#include "domain/OutputPath.h"

#include "core/Logger.h"
#include "core/ProjectInfo.h"

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <linux/fs.h>
#include <linux/magic.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/vfs.h>
#include <system_error>
#include <unistd.h>

namespace fs = std::filesystem;

namespace lcs {
namespace {

constexpr std::size_t kMaxNameBytes = 200; // Leaves room for an extension and a suffix.

std::string systemMessage(int error) {
    return std::system_category().message(error);
}

std::string localTime(std::chrono::system_clock::time_point time, const char* format) {
    const std::time_t seconds = std::chrono::system_clock::to_time_t(time);
    std::tm local{};
    localtime_r(&seconds, &local);
    char buffer[32];
    const auto length = std::strftime(buffer, sizeof buffer, format, &local);
    return {buffer, length};
}

std::string environment(const char* name) {
    const char* value = std::getenv(name);
    return value ? value : "";
}

/// Programs started from the terminal of another snap inherit its variables, hence the name.
bool insideOurSnap() {
    return environment("SNAP_NAME") == project::kExecutable && !environment("SNAP").empty();
}

/// \return true if \p path is \p directory or lies below it.
bool isWithin(const fs::path& path, const fs::path& directory) {
    const fs::path relative = path.lexically_relative(directory);
    return !relative.empty() && *relative.begin() != "..";
}

/// \return the replacement of \p key, or false for an unknown placeholder.
bool substitute(std::string_view key, const FilenameContext& context, std::string& out) {
    using namespace std::chrono;
    if (key == "date") {
        out += localTime(context.time, "%Y-%m-%d");
    } else if (key == "time") {
        out += localTime(context.time, "%H-%M-%S");
    } else if (key == "ms") {
        char text[8];
        std::snprintf(
            text, sizeof text, "%03d",
            static_cast<int>(duration_cast<milliseconds>(context.time.time_since_epoch()).count() %
                             1000));
        out += text;
    } else if (key == "target") {
        out += context.target;
    } else if (key == "app") {
        out += context.application;
    } else if (key == "n") {
        out += std::to_string(context.counter);
    } else {
        return false;
    }
    return true;
}

/// Shared by expansion and validation. \return false when a placeholder is unknown.
bool expand(std::string_view pattern, const FilenameContext& context, std::string& out) {
    bool known = true;
    for (std::size_t i = 0; i < pattern.size(); ++i) {
        const auto close = pattern[i] == '{' ? pattern.find('}', i) : std::string_view::npos;
        if (close == std::string_view::npos) {
            out += pattern[i];
            continue;
        }
        if (!substitute(pattern.substr(i + 1, close - i - 1), context, out)) {
            known = false;
        }
        i = close;
    }
    return known;
}

/// Truncates without splitting a UTF-8 sequence.
void truncateUtf8(std::string& text, std::size_t limit) {
    if (text.size() <= limit) {
        return;
    }
    while (limit > 0 && (static_cast<unsigned char>(text[limit]) & 0xC0) == 0x80) {
        --limit;
    }
    text.resize(limit);
}

} // namespace

std::string expandFilename(std::string_view pattern, const FilenameContext& context) {
    std::string name;
    expand(pattern, context, name);
    for (char& c : name) {
        if (c == '/' || c == '\\' || static_cast<unsigned char>(c) < 0x20 || c == 0x7f) {
            c = '_';
        }
    }
    while (!name.empty() && (name.front() == '.' || name.front() == ' ')) {
        name.erase(name.begin()); // No hidden files, "." or "..".
    }
    truncateUtf8(name, kMaxNameBytes);
    return name.empty() ? "capture" : name;
}

Status validateFilenamePattern(std::string_view pattern) {
    std::string ignored;
    if (pattern.empty()) {
        return Error(ErrorCode::InvalidArgument, "the file name pattern is empty");
    }
    if (!expand(pattern, {}, ignored)) {
        return Error(ErrorCode::InvalidArgument,
                     "the file name pattern has an unknown placeholder");
    }
    return {};
}

fs::path expandUserPath(std::string_view text) {
    std::string out;
    const auto env = [](const std::string& name) {
        const std::string value = environment(name.c_str());
        return name == "HOME" ? leaveSnapHome(value).string() : value;
    };
    std::size_t i = 0;
    if (!text.empty() && text[0] == '~' && (text.size() == 1 || text[1] == '/')) {
        out = env("HOME");
        i = 1;
    }
    for (; i < text.size(); ++i) {
        if (text[i] != '$') {
            out += text[i];
            continue;
        }
        std::size_t end = i + 1;
        while (end < text.size() &&
               (std::isalnum(static_cast<unsigned char>(text[end])) || text[end] == '_')) {
            ++end;
        }
        out += env(std::string(text.substr(i + 1, end - i - 1)));
        i = end - 1;
    }
    return fs::path(out).lexically_normal();
}

fs::path leaveSnapHome(const fs::path& path) {
    const std::string home = environment("HOME");
    const std::string realHome = environment("SNAP_REAL_HOME");
    if (!insideOurSnap() || home.empty() || realHome.empty() || !isWithin(path, home)) {
        return path;
    }
    const fs::path relative = path.lexically_relative(home);
    return relative == "." ? fs::path(realHome) : fs::path(realHome) / relative;
}

Status checkVisibleOutsideSnap(const fs::path& directory) {
    if (!insideOurSnap()) {
        return {};
    }
    std::error_code ec;
    const fs::path real = fs::weakly_canonical(directory, ec);
    if (!isWithin(ec ? directory.lexically_normal() : real, "/tmp")) {
        return {};
    }
    return Error(ErrorCode::InvalidDestination,
                 "the snap has a private /tmp, so nobody could find a file in '" +
                     directory.string() + "'; use a visible folder of your home directory");
}

Status prepareDirectory(const fs::path& directory, std::uint64_t minimumFreeBytes) {
    if (!directory.is_absolute()) {
        return Error(ErrorCode::InvalidDestination,
                     "destination '" + directory.string() + "' is not an absolute path");
    }
    std::error_code ec;
    fs::create_directories(directory, ec);
    if (ec && !fs::is_directory(directory)) {
        const auto code = ec == std::errc::permission_denied ? ErrorCode::PermissionDenied
                                                             : ErrorCode::InvalidDestination;
        return Error(code, "cannot create '" + directory.string() + "': " + ec.message());
    }
    if (!fs::is_directory(directory, ec)) {
        return Error(ErrorCode::InvalidDestination,
                     "'" + directory.string() + "' is not a directory");
    }
    if (::access(directory.c_str(), W_OK | X_OK) != 0) {
        return Error(ErrorCode::PermissionDenied,
                     "'" + directory.string() + "' is not writable: " + systemMessage(errno));
    }
    const auto space = fs::space(directory, ec);
    if (ec) {
        return Error(ErrorCode::InvalidDestination,
                     "cannot query free space of '" + directory.string() + "': " + ec.message());
    }
    if (space.available < minimumFreeBytes) {
        return Error(ErrorCode::InsufficientDiskSpace,
                     "only " + std::to_string(space.available / (1024 * 1024)) +
                         " MiB available in '" + directory.string() + "'");
    }
    return {};
}

fs::path uniquePath(const fs::path& desired) {
    std::error_code ec;
    fs::path candidate = desired;
    for (int i = 2; fs::exists(fs::symlink_status(candidate, ec)); ++i) {
        candidate = desired.parent_path() / (desired.stem().string() + " (" + std::to_string(i) +
                                             ")" + desired.extension().string());
    }
    return candidate;
}

PendingFile::PendingFile(fs::path destination, fs::path temporary, UniqueFd fd)
    : destination_(std::move(destination)), temporary_(std::move(temporary)), fd_(std::move(fd)) {}

PendingFile::PendingFile(PendingFile&& other) noexcept
    : destination_(std::move(other.destination_)), temporary_(std::move(other.temporary_)),
      fd_(std::move(other.fd_)) {
    other.temporary_.clear();
}

PendingFile& PendingFile::operator=(PendingFile&& other) noexcept {
    if (this != &other) {
        discard();
        destination_ = std::move(other.destination_);
        temporary_ = std::move(other.temporary_);
        fd_ = std::move(other.fd_);
        other.temporary_.clear();
    }
    return *this;
}

PendingFile::~PendingFile() {
    discard();
}

void PendingFile::discard() noexcept {
    fd_.reset();
    if (!temporary_.empty()) {
        std::error_code ec;
        fs::remove(temporary_, ec);
        temporary_.clear();
    }
}

Status checkPersistentStorage(int fd, const fs::path& directory, const fs::path& sandboxMarker) {
    std::error_code ec;
    struct statfs info {};
    if (!fs::exists(sandboxMarker, ec) || ::fstatfs(fd, &info) != 0 || info.f_type != TMPFS_MAGIC) {
        return {};
    }
    return Error(ErrorCode::InvalidDestination,
                 "the Flatpak sandbox does not share '" + directory.string() +
                     "', so the file would be lost; use a folder in Pictures or Videos, or run: "
                     "flatpak override --user --filesystem=FOLDER org.linuxcapture.Studio");
}

Result<PendingFile> PendingFile::create(fs::path destination) {
    if (auto status = checkVisibleOutsideSnap(destination.parent_path()); !status) {
        return status.error();
    }
    // The extension is preserved because muxers may inspect it.
    const std::string extension = destination.extension().string();
    std::string pattern = (destination.parent_path() / (".lcs-XXXXXX" + extension)).string();
    const int suffix = static_cast<int>(extension.size());
    UniqueFd fd(::mkostemps(pattern.data(), suffix, O_CLOEXEC));
    if (!fd.valid()) {
        const int error = errno;
        return Error(error == EACCES || error == EROFS ? ErrorCode::PermissionDenied
                                                       : ErrorCode::InvalidDestination,
                     "cannot create a file in '" + destination.parent_path().string() +
                         "': " + systemMessage(error));
    }
    PendingFile file(std::move(destination), pattern, std::move(fd));
    if (auto status = checkPersistentStorage(file.fd_.get(), file.destination_.parent_path());
        !status) {
        return status.error(); // The temporary file is removed.
    }
    return file;
}

Status PendingFile::write(const void* data, std::size_t size) {
    const char* cursor = static_cast<const char*>(data);
    while (size > 0) {
        const ssize_t written = ::write(fd_.get(), cursor, size);
        if (written < 0) {
            if (errno == EINTR) {
                continue;
            }
            const int error = errno;
            return Error(error == ENOSPC || error == EDQUOT ? ErrorCode::InsufficientDiskSpace
                                                            : ErrorCode::EncodingFailed,
                         "write failed: " + systemMessage(error));
        }
        cursor += written;
        size -= static_cast<std::size_t>(written);
    }
    return {};
}

Status PendingFile::commit(bool overwrite) {
    if (::fsync(fd_.get()) != 0) {
        return Error(ErrorCode::EncodingFailed, "fsync failed: " + systemMessage(errno));
    }
    // The temporary file is private; the published file follows the user's umask.
    // umask(2) can only be read by writing it, hence the one-time evaluation.
    static const mode_t mask = [] {
        const mode_t current = ::umask(0077);
        ::umask(current);
        return current;
    }();
    if (::fchmod(fd_.get(), 0666 & ~mask) != 0) {
        logWarning("storage", "cannot adjust file permissions: " + systemMessage(errno));
    }
    int outcome = 0;
    if (overwrite) {
        outcome = ::rename(temporary_.c_str(), destination_.c_str());
    } else {
        outcome = static_cast<int>(::syscall(SYS_renameat2, AT_FDCWD, temporary_.c_str(), AT_FDCWD,
                                             destination_.c_str(), RENAME_NOREPLACE));
        if (outcome != 0 && (errno == EINVAL || errno == ENOSYS)) {
            // File systems without RENAME_NOREPLACE (some FUSE and NFS mounts): link(2) also
            // fails with EEXIST; if hard links are missing too, fall back to a checked rename.
            outcome = ::link(temporary_.c_str(), destination_.c_str());
            if (outcome == 0) {
                ::unlink(temporary_.c_str());
            } else if (errno != EEXIST) {
                std::error_code ec;
                if (fs::exists(fs::symlink_status(destination_, ec))) {
                    errno = EEXIST;
                } else {
                    outcome = ::rename(temporary_.c_str(), destination_.c_str());
                }
            }
        }
    }
    if (outcome != 0) {
        const int error = errno;
        return Error(error == EEXIST ? ErrorCode::DestinationExists : ErrorCode::InvalidDestination,
                     "cannot publish '" + destination_.string() + "': " + systemMessage(error));
    }
    temporary_.clear();
    fd_.reset();
    return {};
}

} // namespace lcs
