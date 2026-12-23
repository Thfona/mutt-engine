#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <vector>

#include "mutt/corgi/scene_edit.h"

namespace mutt::shepherd {

// What a command did to one object. Either side is empty if the object did not exist.
struct ObjectPatch {
    Id64 id{};
    std::optional<corgi::ObjectState> before{};
    std::optional<corgi::ObjectState> after{};
};

// One step in the Edit menu. See docs/specs/shepherd.md §3.2.
struct Command {
    std::string name;
    std::vector<ObjectPatch> objects{};

    // Roughly how much memory it needs, in bytes.
    std::size_t size() const;
};

struct HistoryLimits {
    std::size_t commands = 500;
    std::size_t bytes = std::size_t{256} * 1024 * 1024;
};

// The commands that can be undone and redone. It does not carry them out.
class History {
public:
    explicit History(HistoryLimits limits = {}) : limits_(limits) {}

    // Forgets everything that was undone, and the oldest commands if there are too many. The new one always stays.
    void add(Command command);
    // nullptr if there is none. The pointer is valid until a command is added.
    const Command* nextUndo() const { return position_ > 0 ? &entries_[position_ - 1].command : nullptr; }
    const Command* nextRedo() const { return position_ < entries_.size() ? &entries_[position_].command : nullptr; }
    // Move past the command that the functions above return.
    void stepBack();
    void stepForward();

    void clear();
    void markSaved() { saved_ = current(); }
    // Counts as changed until the next save, because the file is not what was saved before.
    void markUnsaved() { saved_ = ~std::uint64_t{0}; }
    // Whether anything differs from the state that was last saved.
    bool isChanged() const { return saved_ != current(); }

    std::size_t commandCount() const { return entries_.size(); }
    std::size_t bytes() const { return bytes_; }

private:
    struct Entry {
        Command command;
        std::size_t size;
        std::uint64_t serial;
    };
    // Names the state after the last command that was not undone. A state that is gone for good is never named again.
    std::uint64_t current() const { return position_ > 0 ? entries_[position_ - 1].serial : base_; }

    HistoryLimits limits_;
    std::deque<Entry> entries_;
    std::size_t position_ = 0;  // number of entries that are not undone
    std::size_t bytes_ = 0;
    std::uint64_t base_ = 0;  // the state before the first entry
    std::uint64_t lastSerial_ = 0;
    std::uint64_t saved_ = 0;
};

}  // namespace mutt::shepherd
