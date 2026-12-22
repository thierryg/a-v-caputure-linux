// SPDX-License-Identifier: MIT
#include "core/Logger.h"

#include "core/ProjectInfo.h"

#include "core/Handle.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <ctime>
#include <fcntl.h>
#include <memory>
#include <mutex>
#include <sys/stat.h>
#include <syslog.h>

namespace lcs {
namespace {

constexpr std::size_t kRingCapacity = 500;
constexpr off_t kMaxLogFileBytes = 5 * 1024 * 1024;

/// Escapes control characters so that untrusted text (window titles) cannot forge records.
std::string escaped(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    for (const char c : text) {
        if (c == '"' || c == '\\') {
            out += '\\';
            out += c;
        } else if (c == '\n') {
            out += "\\n";
        } else if (static_cast<unsigned char>(c) < 0x20 || c == 0x7f) {
            out += '?';
        } else {
            out += c;
        }
    }
    return out;
}

} // namespace

std::string_view toString(LogLevel level) noexcept {
    switch (level) {
    case LogLevel::Error:
        return "ERROR";
    case LogLevel::Warning:
        return "WARNING";
    case LogLevel::Info:
        return "INFO";
    case LogLevel::Debug:
        return "DEBUG";
    case LogLevel::Trace:
        return "TRACE";
    }
    return "INFO";
}

std::optional<LogLevel> parseLogLevel(std::string_view text) {
    std::string upper(text);
    std::transform(upper.begin(), upper.end(), upper.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    for (const auto level :
         {LogLevel::Error, LogLevel::Warning, LogLevel::Info, LogLevel::Debug, LogLevel::Trace}) {
        if (upper == toString(level)) {
            return level;
        }
    }
    return std::nullopt;
}

std::string LogRecord::format() const {
    using namespace std::chrono;
    const auto ms = duration_cast<milliseconds>(time.time_since_epoch()).count() % 1000;
    const std::time_t seconds = system_clock::to_time_t(time);
    std::tm utc{};
    gmtime_r(&seconds, &utc);
    char stamp[40];
    const auto length = std::strftime(stamp, sizeof stamp, "%Y-%m-%dT%H:%M:%S", &utc);
    std::snprintf(stamp + length, sizeof stamp - length, ".%03dZ", static_cast<int>(ms));

    std::string line = stamp;
    line.append(" ").append(toString(level)).append(" [").append(component).append("] ");
    line += escaped(message);
    for (const auto& [key, value] : fields) {
        line.append(" ").append(key).append("=\"").append(escaped(value)).append("\"");
    }
    return line;
}

Logger& Logger::instance() {
    static Logger logger;
    return logger;
}

int Logger::addSink(Sink sink) {
    const std::lock_guard lock(mutex_);
    const int id = nextId_++;
    sinks_.emplace_back(id, std::move(sink));
    return id;
}

void Logger::removeSink(int id) {
    const std::lock_guard lock(mutex_);
    std::erase_if(sinks_, [id](const auto& entry) { return entry.first == id; });
}

void Logger::log(LogLevel level, std::string_view component, std::string message,
                 std::initializer_list<LogField> fields) {
    if (!enabled(level)) {
        return;
    }
    LogRecord record;
    record.time = std::chrono::system_clock::now();
    record.level = level;
    record.component = component;
    record.message = std::move(message);
    for (const auto& [key, value] : fields) {
        record.fields.emplace_back(std::string(key), value);
    }

    const std::lock_guard lock(mutex_);
    for (const auto& [id, sink] : sinks_) {
        sink(record);
    }
    if (ring_.size() < kRingCapacity) {
        ring_.push_back(std::move(record));
    } else {
        ring_[ringNext_] = std::move(record);
        ringNext_ = (ringNext_ + 1) % kRingCapacity;
    }
}

std::vector<LogRecord> Logger::recent() const {
    const std::lock_guard lock(mutex_);
    std::vector<LogRecord> out;
    out.reserve(ring_.size());
    for (std::size_t i = 0; i < ring_.size(); ++i) {
        out.push_back(ring_[(ringNext_ + i) % ring_.size()]);
    }
    return out;
}

Logger::Sink Logger::stderrSink() {
    return [](const LogRecord& record) { std::fprintf(stderr, "%s\n", record.format().c_str()); };
}

Logger::Sink Logger::fileSink(const std::string& path) {
    struct stat info {};
    if (::stat(path.c_str(), &info) == 0 && info.st_size > kMaxLogFileBytes) {
        if (std::rename(path.c_str(), (path + ".1").c_str()) != 0) {
            std::fprintf(stderr, "cannot rotate log file %s\n", path.c_str());
        }
    }
    constexpr mode_t kOwnerOnly = 0600;
    auto fd = std::make_shared<UniqueFd>(
        ::open(path.c_str(), O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, kOwnerOnly));
    if (!fd->valid()) {
        std::fprintf(stderr, "cannot open log file %s\n", path.c_str());
    }
    return [fd](const LogRecord& record) {
        if (!fd->valid()) {
            return;
        }
        const std::string line = record.format() + "\n";
        if (::write(fd->get(), line.data(), line.size()) < 0) {
            fd->reset(); // Disk full or revoked: stop trying; other sinks keep working.
            std::fprintf(stderr, "log file became unwritable; file logging disabled\n");
        }
    };
}

Logger::Sink Logger::syslogSink() {
    static std::once_flag opened;
    std::call_once(opened, [] { ::openlog(project::kExecutable, LOG_PID, LOG_USER); });
    return [](const LogRecord& record) {
        static constexpr std::array priorities{LOG_ERR, LOG_WARNING, LOG_INFO, LOG_DEBUG,
                                               LOG_DEBUG};
        // "%s": the text is data, never a format string.
        ::syslog(priorities.at(static_cast<std::size_t>(record.level)), "%s",
                 record.format().c_str());
    };
}

void logError(std::string_view component, const Error& error) {
    Logger::instance().log(LogLevel::Error, component, error.message(),
                           {{"category", std::string(toString(error.category()))},
                            {"code", std::string(toString(error.code()))}});
}
void logError(std::string_view component, std::string message, std::initializer_list<LogField> f) {
    Logger::instance().log(LogLevel::Error, component, std::move(message), f);
}
void logWarning(std::string_view component, std::string message,
                std::initializer_list<LogField> f) {
    Logger::instance().log(LogLevel::Warning, component, std::move(message), f);
}
void logInfo(std::string_view component, std::string message, std::initializer_list<LogField> f) {
    Logger::instance().log(LogLevel::Info, component, std::move(message), f);
}
void logDebug(std::string_view component, std::string message, std::initializer_list<LogField> f) {
    Logger::instance().log(LogLevel::Debug, component, std::move(message), f);
}
void logTrace(std::string_view component, std::string message, std::initializer_list<LogField> f) {
    Logger::instance().log(LogLevel::Trace, component, std::move(message), f);
}

} // namespace lcs
