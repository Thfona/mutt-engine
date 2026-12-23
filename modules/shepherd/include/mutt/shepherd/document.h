#pragma once

#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "mutt/corgi/world.h"
#include "mutt/engine/engine.h"
#include "mutt/shepherd/history.h"
#include "mutt/shepherd/scene_objects.h"

namespace mutt::shepherd {

// The open scene and its history. Every change goes through a CommandScope. See docs/specs/shepherd.md §3.
class Document final : public SceneObjects {
public:
    // Starts with an empty scene. The engine must outlive the document.
    explicit Document(Engine& engine, HistoryLimits limits = {});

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

    // Takes over what changed script files declare now. The asset manager must have loaded them. Not while a CommandScope
    // is open. Problems are logged.
    void reloadScripts(std::span<const std::string> paths);

    // --- Files of the project ---

    // Carries out the moves and texts of a command, and adds it to the history. It is all or nothing. The open scene
    // follows its file, and the asset manager and the project settings are up to date afterwards.
    Result<void> changeFiles(Command command);
    // Called after each change to files that this document made, also by undo and redo.
    void onFilesChanged(std::function<void(const labrador::FileChanges&)> listener) { listener_ = std::move(listener); }
    Engine& engine() const { return engine_; }

    // --- History ---

    const History& history() const { return history_; }
    // Does nothing if there is no such command. Refused while a CommandScope is open. If other programs have changed the
    // files of a command, it is forgotten, and the error says why.
    Result<void> undo();
    Result<void> redo();

private:
    friend class CommandScope;

    void replaced(std::string path);
    void remember(std::string text);
    Result<void> apply(const Command& command, bool forward);
    Result<void> applyTiles(std::span<const TilePatch> patches, bool forward);
    Result<void> applyFiles(const Command& command, bool forward);
    // Renamed layers get their current names.
    void renameLayers();
    Result<std::string> filePath(const std::string& path) const;

    Engine& engine_;
    std::string path_;
    // The file as it was last read or written.
    std::string fileText_;
    std::optional<newfoundland::FileStamp> fileStamp_;
    History history_;
    std::function<void(const labrador::FileChanges&)> listener_;
    bool editing_ = false;
};

}  // namespace mutt::shepherd
