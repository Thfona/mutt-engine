#pragma once

#include <array>
#include <cstdint>
#include <deque>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "mutt/beagle/log.h"
#include "mutt/labrador/asset_index.h"
#include "mutt/shepherd/scene_objects.h"

// What the Log panel shows. See docs/specs/shepherd.md §4.8.

namespace mutt::shepherd {

struct LogEntry {
    beagle::LogMessage message;  // the first one
    int count = 1;               // of the same message in a row
    std::uint64_t number = 0;    // never used twice
};

struct LogFilter {
    bool info = true;  // also debug messages
    bool warnings = true;
    bool errors = true;
    std::string category{};  // empty for all
    std::string text{};
    bool accepts(const beagle::LogMessage& message) const;
};

// Collects messages from any thread. The oldest are dropped if there are too many.
class LogHistory final : public beagle::LogSink {
public:
    static constexpr std::size_t limit = 5000;

    void write(const beagle::LogMessage& message) override;
    void clear();

    // Changes with every message, so that a panel knows when to ask again.
    std::uint64_t version() const;
    std::vector<LogEntry> entries(const LogFilter& filter) const;
    std::set<std::string> categories() const;
    struct Counts {
        int info = 0;
        int warnings = 0;
        int errors = 0;
    };
    Counts counts() const;

private:
    mutable std::mutex mutex_;
    std::deque<LogEntry> entries_;
    Counts counts_;
    std::uint64_t version_ = 0;
    std::uint64_t nextNumber_ = 1;
};

struct AssetPlace {
    std::string path;
    int line = 0;  // 0 if the message names none
    friend bool operator==(const AssetPlace&, const AssetPlace&) = default;
};
// The first file of the project in a message, such as res://scripts/player.lua:12.
std::optional<AssetPlace> assetNamedIn(const labrador::AssetIndex& index, std::string_view text);

// The first object whose name is quoted in a message. An empty ID if there is none.
Id64 objectNamedIn(const SceneObjects& scene, std::string_view text);

}  // namespace mutt::shepherd
