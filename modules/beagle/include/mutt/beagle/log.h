#pragma once

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "mutt/basenji/result.h"

// Logging, see docs/specs/beagle.md §1. Everything here is safe from any thread.

namespace mutt::beagle {

enum class Severity { Debug, Info, Warning, Error };

std::string_view severityName(Severity severity);
// Accepts debug, info, warning, and error.
std::optional<Severity> parseSeverity(std::string_view name);

struct LogMessage {
    std::chrono::system_clock::time_point time;
    Severity severity = Severity::Info;
    std::string category;  // a module's breed name, or "script"
    std::string text;
};

// One line without a line break: 14:03:07.125 WARNING [labrador] missing texture res://hero.png
std::string formatMessage(const LogMessage& message);

// Receives messages one at a time, in order.
class LogSink {
public:
    virtual ~LogSink() = default;
    virtual void write(const LogMessage& message) = 0;
};

class ConsoleSink final : public LogSink {
public:
    void write(const LogMessage& message) override;
};

// Keeps messages in memory, for tests and the editor.
class MemorySink final : public LogSink {
public:
    void write(const LogMessage& message) override;

    std::vector<LogMessage> messages() const;
    std::size_t count(Severity severity) const;
    std::size_t errorCount() const { return count(Severity::Error); }
    std::size_t warningCount() const { return count(Severity::Warning); }
    bool contains(std::string_view text) const;
    void clear();

private:
    mutable std::mutex mutex_;
    std::vector<LogMessage> messages_;
};

class Logger {
public:
    using Clock = std::function<std::chrono::system_clock::time_point()>;

    Logger();
    ~Logger();
    Logger(const Logger&) = delete;
    Logger& operator=(const Logger&) = delete;

    void addSink(std::shared_ptr<LogSink> sink);
    void removeSink(const LogSink* sink);

    // Starts writing to a file, beginning with the messages logged so far. The previous files are kept as
    // <name>.1.log to <name>.5.log. The folder must exist.
    Result<void> openFile(const std::string& path);
    void closeFile();

    void setMinimumSeverity(Severity severity) { minimum_ = severity; }
    bool accepts(Severity severity) const { return severity >= minimum_.load(std::memory_order_relaxed); }

    void write(Severity severity, std::string_view category, std::string text);

    // For messages that may come every frame. The first one with a given key is written in full. Later ones are counted
    // and summarized once per second. A key that stays quiet for a whole second starts over.
    void writeRepeating(std::string_view key, Severity severity, std::string_view category, std::string text);
    // Writes summaries that are due. Called once per frame.
    void flushRepeated();
    // The same for all of them at once. Each is then written in full the next time.
    void forgetRepeated();

    // Replaces the source of timestamps, for tests. An empty function restores the real clock.
    void setClock(Clock clock);

private:
    struct FileSink;
    struct Repeat {
        std::chrono::system_clock::time_point windowStart;
        std::size_t count = 0;
        Severity severity = Severity::Info;
        std::string category;
        std::string text;
    };

    void dispatch(const LogMessage& message);
    void flushRepeatedLocked(std::chrono::system_clock::time_point now, std::chrono::seconds window);
    std::chrono::system_clock::time_point now() const;

    std::recursive_mutex mutex_;
    std::vector<std::shared_ptr<LogSink>> sinks_;
    std::unique_ptr<FileSink> file_;
    std::vector<LogMessage> pending_;  // messages logged before the file was opened
    bool keepPending_ = true;
    std::unordered_map<std::string, Repeat> repeats_;
    Clock clock_;
    std::atomic<Severity> minimum_;
};

// The logger used by the whole program.
Logger& logger();

}  // namespace mutt::beagle

#define MUTT_LOG(severity, category, ...)                                                        \
    do {                                                                                         \
        if (::mutt::beagle::logger().accepts(severity)) {                                        \
            ::mutt::beagle::logger().write(severity, category, ::std::format(__VA_ARGS__));      \
        }                                                                                        \
    } while (false)

#if MUTT_DEV
#define MUTT_LOG_DEBUG(category, ...) MUTT_LOG(::mutt::beagle::Severity::Debug, category, __VA_ARGS__)
#else
#define MUTT_LOG_DEBUG(category, ...) static_cast<void>(0)
#endif
#define MUTT_LOG_INFO(category, ...) MUTT_LOG(::mutt::beagle::Severity::Info, category, __VA_ARGS__)
#define MUTT_LOG_WARN(category, ...) MUTT_LOG(::mutt::beagle::Severity::Warning, category, __VA_ARGS__)
#define MUTT_LOG_ERROR(category, ...) MUTT_LOG(::mutt::beagle::Severity::Error, category, __VA_ARGS__)
