// SPDX-License-Identifier: MIT
/// \file Result.h
/// \brief Minimal value-or-error type.
///
/// std::expected is a C++23 facility that GCC 11 (Ubuntu 22.04 LTS) does not
/// ship. Result<T> covers the subset the application needs and can be replaced
/// by an alias once the minimum compiler is raised (see ADR-0005).
#pragma once

#include "core/Error.h"

#include <optional>
#include <utility>
#include <variant>

namespace lcs {

template <typename T>
class [[nodiscard]] Result {
public:
    Result(T value) : storage_(std::in_place_index<0>, std::move(value)) {}
    Result(Error error) : storage_(std::in_place_index<1>, std::move(error)) {}

    [[nodiscard]] bool ok() const noexcept { return storage_.index() == 0; }
    explicit operator bool() const noexcept { return ok(); }

    /// \pre ok() — otherwise std::bad_variant_access is thrown.
    [[nodiscard]] T& value() & { return std::get<0>(storage_); }
    [[nodiscard]] const T& value() const& { return std::get<0>(storage_); }
    [[nodiscard]] T&& value() && { return std::get<0>(std::move(storage_)); }

    /// \pre !ok()
    [[nodiscard]] const Error& error() const { return std::get<1>(storage_); }

    T* operator->() { return &value(); }
    const T* operator->() const { return &value(); }
    T& operator*() & { return value(); }
    const T& operator*() const& { return value(); }

private:
    std::variant<T, Error> storage_;
};

template <>
class [[nodiscard]] Result<void> {
public:
    Result() = default;
    Result(Error error) : error_(std::move(error)) {}

    [[nodiscard]] bool ok() const noexcept { return !error_.has_value(); }
    explicit operator bool() const noexcept { return ok(); }
    /// \pre !ok()
    [[nodiscard]] const Error& error() const { return error_.value(); }

private:
    std::optional<Error> error_;
};

/// Outcome of an operation that yields no value.
using Status = Result<void>;

} // namespace lcs
