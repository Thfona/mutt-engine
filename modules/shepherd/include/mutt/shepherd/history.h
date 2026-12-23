#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "mutt/corgi/scene_edit.h"
#include "mutt/dachshund/tilemap.h"

namespace mutt::shepherd {

// What a command did to one object. Either side is empty if the object did not exist.
struct ObjectPatch {
    Id64 id{};
    std::optional<corgi::ObjectState> before{};
    std::optional<corgi::ObjectState> after{};
};

// Cells of a tilemap. Only those that changed, because a map can be large.
struct TilePatch {
    Id64 object{};
    Id64 component{};
    std::vector<dachshund::CellTile> before{};
    std::vector<dachshund::CellTile> after{};
};

// A file or folder that was moved. The .meta file goes along. Paths start in the project folder. Creating something moves
// it out of the trash, and deleting it moves it there, so that undo never destroys what is in a file.
struct FileMove {
    std::string from;
    std::string to;
};

// The content of a text file, such as import settings or the project file.
struct TextPatch {
    std::string path;
    std::string before;
    std::string after;
};

// One step in the Edit menu. See docs/specs/shepherd.md §3.2.
struct Command {
    std::string name;
    // The file that the objects belong to: 0 for the scene, and another number for each prefab that was opened.
    int page = 0;
    // Carried out before the objects, and undone after them.
    std::vector<TilePatch> tiles{};
    std::vector<ObjectPatch> objects{};
    // Files are changed on disk at once, and always before the objects. First all moves, in this order, and then the texts.
    std::vector<FileMove> moves{};
    std::vector<TextPatch> texts{};

    // Otherwise the open scene stays the same, and counts as saved if it did before.
    bool changesScene() const { return !objects.empty() || !tiles.empty(); }
    bool changesFiles() const { return !moves.empty() || !texts.empty(); }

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
    // Forget these commands, because they cannot be carried out any more.
    void dropUndo();
    void dropRedo();

    void clear();
    void markSaved(int page = 0) { saved_[page] = current(page); }
    // Counts as changed until the next save, because the file is not what was saved before.
    void markUnsaved(int page = 0) { saved_[page] = ~std::uint64_t{0}; }
    // Whether anything differs from the state that was last saved.
    bool isChanged(int page = 0) const;
    // Drops every command of this file, which then counts as saved.
    void forget(int page);

    std::size_t commandCount() const { return entries_.size(); }
    std::size_t bytes() const { return bytes_; }

private:
    struct Entry {
        Command command;
        std::size_t size;
        std::uint64_t serial;
        bool changesScene;
    };
    void drop(std::size_t index);
    // Names the state of a file after the last command that was not undone. A state that is gone for good is never
    // named again.
    std::uint64_t current(int page) const;

    HistoryLimits limits_;
    std::deque<Entry> entries_;
    std::size_t position_ = 0;  // number of entries that are not undone
    std::size_t bytes_ = 0;
    std::uint64_t lastSerial_ = 0;
    std::uint64_t start_ = 0;  // the state of every file that is not listed below
    std::map<int, std::uint64_t> base_;  // the state before the first entry
    std::map<int, std::uint64_t> saved_;
};

}  // namespace mutt::shepherd
