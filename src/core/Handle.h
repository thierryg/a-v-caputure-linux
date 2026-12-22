// SPDX-License-Identifier: MIT
/// \file Handle.h
/// \brief RAII helpers for C library handles and file descriptors.
#pragma once

#include <cstdlib>
#include <memory>
#include <unistd.h>
#include <utility>

namespace lcs {

/// Stateless deleter calling a C function: `CHandle<FILE, fclose>`.
template <auto Function>
struct CDeleter {
    template <typename T>
    void operator()(T* pointer) const noexcept {
        Function(pointer);
    }
};

template <typename T, auto Function>
using CHandle = std::unique_ptr<T, CDeleter<Function>>;

/// Deleter for libav-style `void f(T**)` functions.
template <auto Function>
struct CPtrPtrDeleter {
    template <typename T>
    void operator()(T* pointer) const noexcept {
        Function(&pointer);
    }
};

template <typename T, auto Function>
using CPtrPtrHandle = std::unique_ptr<T, CPtrPtrDeleter<Function>>;

/// For replies allocated with malloc() by libxcb.
template <typename T>
using MallocHandle = CHandle<T, std::free>;

/// Exclusive owner of a POSIX file descriptor.
class UniqueFd {
public:
    UniqueFd() = default;
    explicit UniqueFd(int fd) noexcept : fd_(fd) {}
    UniqueFd(UniqueFd&& other) noexcept : fd_(std::exchange(other.fd_, -1)) {}
    UniqueFd& operator=(UniqueFd&& other) noexcept {
        if (this != &other) {
            reset(std::exchange(other.fd_, -1));
        }
        return *this;
    }
    UniqueFd(const UniqueFd&) = delete;
    UniqueFd& operator=(const UniqueFd&) = delete;
    ~UniqueFd() { reset(); }

    [[nodiscard]] int get() const noexcept { return fd_; }
    [[nodiscard]] bool valid() const noexcept { return fd_ >= 0; }
    /// Transfers ownership to the caller.
    [[nodiscard]] int release() noexcept { return std::exchange(fd_, -1); }
    void reset(int fd = -1) noexcept {
        if (fd_ >= 0) {
            ::close(fd_);
        }
        fd_ = fd;
    }

private:
    int fd_ = -1;
};

} // namespace lcs
