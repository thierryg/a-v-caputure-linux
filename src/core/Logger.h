// SPDX-License-Identifier: MIT
/// \file Logger.h
/// \brief Structured, thread-safe logging.
///
/// Image or audio payloads must never be passed to the logger. Only metadata
/// such as sizes, formats, and identifiers is allowed (see docs/SECURITY.md).
#pragma once

#include "core/Error.h"

#include <atomic>
#include <chrono>
#include <cstddef>
#include <functional>
#include <initializer_list>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace lcs {

enum class LogLevel { Error = 0, Warning, Info, Debug, Trace };

[[nodiscard]] std::string_view toString(LogLevel level) noexcept;
/// Case-insensitive parse of "ERROR", "WARNING", "INFO", "DEBUG", or "TRACE".
[[nodiscard]] std::optional<LogLevel> parseLogLevel(std::string_view text);

/// Key/value context attached to a log record.
using LogField = std::pair<std::string_view, std::string>;

/// One immutable log entry.
struct LogRecord {
    std::chrono::system_clock::time_point time;
    LogLevel level = LogLevel::Info;
    std::string component;
    std::string message;
    std::vector<std::pair<std::string, std::string>> fields;

    /// Renders `2026-01-31T12:00:00.123Z INFO  [component] message key="value"`.
    [[nodiscard]] std::string format() const;
};

/// Process-wide log dispatcher.
///
/// A single instance is justified: records originate in threads and C callbacks
/// that have no access to the composition root (ADR-0006).
class Logger {
public:
    using Sink = std::function<void(const LogRecord&)>;

    static Logger& instance();

    Logger(const Logger&) = delete;
    Logger& operator=(const Logger&) = delete;

    void setLevel(LogLevel level) noexcept { level_.store(level, std::memory_order_relaxed); }
    [[nodiscard]] LogLevel level() const noexcept { return level_.load(std::memory_order_relaxed); }
    [[nodiscard]] bool enabled(LogLevel level) const noexcept { return level <= this->level(); }

    /// Registers a sink and returns an identifier for removeSink().
    int addSink(Sink sink);
    void removeSink(int id);

    void log(LogLevel level, std::string_view component, std::string message,
             std::initializer_list<LogField> fields = {});

    /// Copy of the most recent records, used by the Diagnostics page.
    [[nodiscard]] std::vector<LogRecord> recent() const;

    /// Creates a sink writing to standard error.
    [[nodiscard]] static Sink stderrSink();
    /// Sends records to syslog(3), that is, to journald, rsyslog, or syslog-ng. The packaged
    /// rsyslog rule stores them in /var/log/linux-capture-studio/application.log.
    [[nodiscard]] static Sink syslogSink();
    /// Creates a sink appending to \p path (mode 0600), rotated once at 5 MiB.
    [[nodiscard]] static Sink fileSink(const std::string& path);

private:
    Logger() = default;

    std::atomic<LogLevel> level_{LogLevel::Info};
    mutable std::mutex mutex_;
    std::vector<std::pair<int, Sink>> sinks_;
    std::vector<LogRecord> ring_;
    std::size_t ringNext_ = 0;
    int nextId_ = 1;
};

/// Convenience front ends. \p component names the emitting module, e.g. "capture.x11".
void logError(std::string_view component, const Error& error);
void logError(std::string_view component, std::string message,
              std::initializer_list<LogField> f = {});
void logWarning(std::string_view component, std::string message,
                std::initializer_list<LogField> f = {});
void logInfo(std::string_view component, std::string message,
             std::initializer_list<LogField> f = {});
void logDebug(std::string_view component, std::string message,
              std::initializer_list<LogField> f = {});
void logTrace(std::string_view component, std::string message,
              std::initializer_list<LogField> f = {});

} // namespace lcs
