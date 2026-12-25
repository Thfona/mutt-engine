#pragma once

#include <condition_variable>
#include <cstddef>
#include <deque>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "mutt/kelpie/tool.h"

// The Model Context Protocol, without the streams that its messages come from. See docs/specs/kelpie.md §2.

namespace mutt::kelpie {

struct ServerInfo {
    std::string version;       // of the engine
    std::string instructions;  // how the tools belong together, for the assistant
};

// Answers one message after the other.
class Server {
public:
    // In the first one, each request names its version. The second one begins with a handshake.
    static constexpr const char* latestVersion = "2026-07-28";
    static constexpr const char* olderVersion = "2025-11-25";
    // Of a message, in bytes.
    static constexpr std::size_t maximumLength = std::size_t{16} << 20;

    Server(ServerInfo info, std::vector<Tool> tools);

    // The answer as one line without its end, or nothing if the message needs none.
    std::optional<std::string> answer(std::string_view message);
    // To a message that is longer than allowed, which was not read.
    static std::string answerTooLong();

    const std::vector<Tool>& tools() const { return tools_; }

private:
    collie::Object discover() const;
    collie::Object list(bool isLatest) const;
    collie::Object call(const Tool& tool, const collie::Object& values) const;
    collie::Object identity() const;

    ServerInfo info_;
    std::vector<Tool> tools_;
    bool greeted_ = false;  // with the handshake of the older version
};

// Messages that wait for the main thread. One that is cancelled before its turn is dropped.
class Inbox {
public:
    // From the thread that reads. A message is empty if it was too long.
    void add(std::optional<std::string> message);
    // Nothing more will come.
    void close();
    struct Message {
        std::optional<std::string> text;
    };
    // Waits for the next one. Nothing if the inbox is closed and everything was taken.
    std::optional<Message> next();

private:
    std::mutex mutex_;
    std::condition_variable changed_;
    std::deque<Message> waiting_;
    bool closed_ = false;
};

// JSON without line breaks.
Result<std::string> writeLine(const collie::Value& value);
std::string toBase64(std::span<const std::byte> bytes);

}  // namespace mutt::kelpie
