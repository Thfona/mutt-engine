#pragma once

#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>

#include "mutt/corgi/world.h"
#include "mutt/engine/engine.h"
#include "mutt/shepherd/history.h"

namespace mutt::shepherd {

// The open scene and its history. Every change goes through a CommandScope. See docs/specs/shepherd.md §3.
class Document {
public:
    // Starts with an empty scene. The engine must outlive the document.
    explicit Document(Engine& engine, HistoryLimits limits = {});
    Document(const Document&) = delete;
    Document& operator=(const Document&) = delete;

    // --- Files. Opening clears the history, so unsaved changes must be dealt with first ---

    // A scene with one camera, which has no path until it is saved.
    void create();
    // The current scene stays open if this fails.
    Result<void> open(const std::string& path);
    Result<void> save();
    Result<void> saveAs(const std::string& path);
    // Such as res://scenes/main.scene. Empty for a new scene.
    const std::string& path() const { return path_; }
    bool isChanged() const { return history_.isChanged(); }
    // What saving would write.
    Result<std::string> text() const { return corgi::writeScene(scene()); }

    // Whether another program changed the file since it was opened or saved. Reads the file only if its size or time
    // differ, so this can be called often.
    bool isChangedOnDisk();
    // The answers to that: opens the new file, or keeps the open version, which then has unsaved changes.
    Result<void> reload() { return open(std::string(path_)); }
    void keepOpenVersion();

    // --- Content ---

    corgi::World& world() const { return *world_; }
    corgi::Scene& scene() const { return world_->scene(); }
    // Objects are tracked by file ID, because one that is deleted and restored gets a new handle. nullptr if there is
    // none with this ID.
    corgi::GameObject* find(Id64 id) const;

    // Takes over what changed script files declare now. The asset manager must have loaded them. Not while a CommandScope
    // is open. Problems are logged.
    void reloadScripts(std::span<const std::string> paths);

    // --- History ---

    const History& history() const { return history_; }
    // Does nothing if there is no such command. Refused while a CommandScope is open.
    Result<void> undo();
    Result<void> redo();

private:
    friend class CommandScope;

    void replaced(std::string path);
    void remember(std::string text);
    Result<void> apply(const Command& command, bool forward);
    Result<std::string> filePath(const std::string& path) const;

    Engine& engine_;
    std::unique_ptr<corgi::World> world_;
    std::string path_;
    // The file as it was last read or written.
    std::string fileText_;
    std::optional<newfoundland::FileStamp> fileStamp_;
    History history_;
    bool editing_ = false;
    mutable std::unordered_map<Id64, Handle<corgi::GameObject>> byId_;
};

}  // namespace mutt::shepherd
