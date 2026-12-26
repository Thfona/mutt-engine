#include "mutt/beagle/log.h"

#ifdef _WIN32
#include <Windows.h>
#include <fcntl.h>
#include <io.h>
#endif

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <filesystem>

namespace mutt::beagle {
namespace {

constexpr int keptFiles = 5;
constexpr std::size_t maximumPending = 10'000;
constexpr std::chrono::seconds repeatWindow{1};

std::filesystem::path toPath(const std::string& utf8) {
    return std::filesystem::path(std::u8string(utf8.begin(), utf8.end()));
}

std::FILE* openForWriting(const std::filesystem::path& path) {
#ifdef _WIN32
    // Another copy of the program can rename this file while it is open, as on other systems. With _wfopen it could not,
    // and would then empty the file.
    const HANDLE handle = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                      nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        return nullptr;
    }
    const int descriptor = _open_osfhandle(reinterpret_cast<intptr_t>(handle), _O_BINARY);
    if (descriptor == -1) {
        CloseHandle(handle);
        return nullptr;
    }
    std::FILE* file = _fdopen(descriptor, "wb");
    if (!file) {
        _close(descriptor);
    }
    return file;
#else
    return std::fopen(path.c_str(), "wb");
#endif
}

// game.log becomes game.1.log, and so on. The oldest file is removed. Failures are ignored, since losing an old log
// must not stop the game.
void rotate(const std::filesystem::path& path) {
    std::error_code ignored;
    auto numbered = [&](int n) {
        std::filesystem::path result = path;
        result.replace_filename(path.stem().native() + std::filesystem::path("." + std::to_string(n)).native() +
                                path.extension().native());
        return result;
    };
    std::filesystem::remove(numbered(keptFiles), ignored);
    for (int i = keptFiles - 1; i >= 1; --i) {
        std::filesystem::rename(numbered(i), numbered(i + 1), ignored);
    }
    std::filesystem::rename(path, numbered(1), ignored);
}

}  // namespace

std::string_view severityName(Severity severity) {
    switch (severity) {
        case Severity::Debug: return "debug";
        case Severity::Info: return "info";
        case Severity::Warning: return "warning";
        case Severity::Error: return "error";
    }
    return "unknown";
}

std::optional<Severity> parseSeverity(std::string_view name) {
    for (Severity severity : {Severity::Debug, Severity::Info, Severity::Warning, Severity::Error}) {
        if (severityName(severity) == name) {
            return severity;
        }
    }
    return std::nullopt;
}

namespace {

std::tm localTime(std::chrono::system_clock::time_point time) {
    const std::time_t seconds = std::chrono::system_clock::to_time_t(time);
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &seconds);
#else
    localtime_r(&seconds, &local);
#endif
    return local;
}

std::string formatDate(std::chrono::system_clock::time_point time) {
    const std::tm local = localTime(time);
    return std::format("{:04}-{:02}-{:02}", local.tm_year + 1900, local.tm_mon + 1, local.tm_mday);
}

}  // namespace

std::string formatMessage(const LogMessage& message) {
    using namespace std::chrono;
    const auto milliseconds = duration_cast<std::chrono::milliseconds>(message.time.time_since_epoch()).count() % 1000;
    const std::tm local = localTime(message.time);
    std::string severity(severityName(message.severity));
    std::ranges::transform(severity, severity.begin(), [](char c) { return static_cast<char>(c - 'a' + 'A'); });
    return std::format("{:02}:{:02}:{:02}.{:03} {:<7} [{}] {}", local.tm_hour, local.tm_min, local.tm_sec,
                       milliseconds, severity, message.category, message.text);
}

void ConsoleSink::write(const LogMessage& message) {
    const std::string line = formatMessage(message) + '\n';
    std::FILE* stream = message.severity >= Severity::Warning ? stderr : stdout;
    std::fwrite(line.data(), 1, line.size(), stream);
    if (message.severity == Severity::Error) {
        std::fflush(stream);
    }
}

void MemorySink::write(const LogMessage& message) {
    std::scoped_lock lock(mutex_);
    messages_.push_back(message);
}

std::vector<LogMessage> MemorySink::messages() const {
    std::scoped_lock lock(mutex_);
    return messages_;
}

std::size_t MemorySink::count(Severity severity) const {
    std::scoped_lock lock(mutex_);
    return static_cast<std::size_t>(std::ranges::count(messages_, severity, &LogMessage::severity));
}

bool MemorySink::contains(std::string_view text) const {
    std::scoped_lock lock(mutex_);
    return std::ranges::any_of(messages_, [&](const LogMessage& m) { return m.text.find(text) != std::string::npos; });
}

void MemorySink::clear() {
    std::scoped_lock lock(mutex_);
    messages_.clear();
}

struct Logger::FileSink {
    std::FILE* file;

    explicit FileSink(std::FILE* f) : file(f) {}
    ~FileSink() { std::fclose(file); }
    FileSink(const FileSink&) = delete;
    FileSink& operator=(const FileSink&) = delete;

    void write(const LogMessage& message) {
        const std::string line = formatMessage(message) + '\n';
        std::fwrite(line.data(), 1, line.size(), file);
        // These must survive a crash.
        if (message.severity >= Severity::Warning) {
            std::fflush(file);
        }
    }
};

Logger::Logger() : minimum_(MUTT_DEV ? Severity::Debug : Severity::Info) {}
Logger::~Logger() = default;

void Logger::addSink(std::shared_ptr<LogSink> sink) {
    std::scoped_lock lock(mutex_);
    sinks_.push_back(std::move(sink));
}

void Logger::removeSink(const LogSink* sink) {
    std::scoped_lock lock(mutex_);
    std::erase_if(sinks_, [&](const auto& s) { return s.get() == sink; });
}

Result<void> Logger::openFile(const std::string& path) {
    std::scoped_lock lock(mutex_);
    file_.reset();
    const std::filesystem::path file = toPath(path);
    rotate(file);
    std::FILE* stream = openForWriting(file);
    if (!stream) {
        return Error(ErrorCode::Io, "could not open the log file " + path);
    }
    file_ = std::make_unique<FileSink>(stream);
    // Messages only have the time.
    file_->write({now(), Severity::Info, "beagle", "the log starts on " + formatDate(now())});
    for (const LogMessage& message : pending_) {
        file_->write(message);
    }
    pending_.clear();
    pending_.shrink_to_fit();
    keepPending_ = false;
    return {};
}

void Logger::closeFile() {
    std::scoped_lock lock(mutex_);
    file_.reset();
}

void Logger::write(Severity severity, std::string_view category, std::string text) {
    if (!accepts(severity)) {
        return;
    }
    std::scoped_lock lock(mutex_);
    dispatch({now(), severity, std::string(category), std::move(text)});
}

void Logger::writeRepeating(std::string_view key, Severity severity, std::string_view category, std::string text) {
    if (!accepts(severity)) {
        return;
    }
    std::scoped_lock lock(mutex_);
    const auto time = now();
    flushRepeatedLocked(time, repeatWindow);
    auto [it, isNew] = repeats_.try_emplace(std::string(key));
    Repeat& repeat = it->second;
    if (!isNew) {
        ++repeat.count;
        return;
    }
    repeat = {time, 0, severity, std::string(category), text};
    dispatch({time, severity, std::string(category), std::move(text)});
}

void Logger::flushRepeated() {
    std::scoped_lock lock(mutex_);
    if (!repeats_.empty()) {
        flushRepeatedLocked(now(), repeatWindow);
    }
}

void Logger::forgetRepeated() {
    std::scoped_lock lock(mutex_);
    flushRepeatedLocked(now(), {});
    repeats_.clear();
}

void Logger::flushRepeatedLocked(std::chrono::system_clock::time_point time, std::chrono::seconds window) {
    for (auto it = repeats_.begin(); it != repeats_.end();) {
        Repeat& repeat = it->second;
        if (time - repeat.windowStart < window) {
            ++it;
        } else if (repeat.count == 0) {
            it = repeats_.erase(it);
        } else {
            // Only the first line is kept, because the full text has already been written once.
            const std::string firstLine = repeat.text.substr(0, repeat.text.find('\n'));
            dispatch({time, repeat.severity, repeat.category,
                      std::format("{} (repeated {} times)", firstLine, repeat.count)});
            repeat.count = 0;
            repeat.windowStart = time;
            ++it;
        }
    }
}

void Logger::setClock(Clock clock) {
    std::scoped_lock lock(mutex_);
    clock_ = std::move(clock);
}

std::chrono::system_clock::time_point Logger::now() const {
    return clock_ ? clock_() : std::chrono::system_clock::now();
}

void Logger::dispatch(const LogMessage& message) {
    for (const auto& sink : sinks_) {
        sink->write(message);
    }
    if (file_) {
        file_->write(message);
    } else if (keepPending_ && pending_.size() < maximumPending) {
        pending_.push_back(message);
    }
}

Logger& logger() {
    static Logger instance;
    return instance;
}

}  // namespace mutt::beagle
