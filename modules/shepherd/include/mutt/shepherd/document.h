#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "mutt/corgi/world.h"
#include "mutt/engine/engine.h"
#include "mutt/shepherd/history.h"
#include "mutt/shepherd/scene_objects.h"

namespace mutt::shepherd {

struct RecoveryCopy;

// The open scene and its history. Every change goes through a CommandScope. See docs/specs/shepherd.md §3.
//
// A prefab can be opened in place of the scene, which stays in memory with its unsaved changes. The world, the path, and
// the text are then those of the prefab. All of them share one history. See docs/specs/shepherd.md §9.1.
class Document final : public SceneObjects {
public:
    // Starts with an empty scene. The engine must outlive the document.
    explicit Document(Engine& engine, HistoryLimits limits = {});

    // --- Files. Opening clears the history, so unsaved changes must be dealt with first ---

    // A scene with one camera, which has no path until it is saved.
    void create();
    // The current scene stays open if this fails.
    Result<void> open(const std::string& path);
    // Saving a prefab also changes its instances in the scene.
    Result<void> save();
    // Only for scenes.
    Result<void> saveAs(const std::string& path);
    // Such as res://scenes/main.scene. Empty for a new scene.
    const std::string& path() const { return pages_[shown_].path; }
    bool isChanged() const { return history_.isChanged(pages_[shown_].id); }
    // Opens copies of unsaved files, which have unsaved changes then. Files that cannot be opened are left out, and the
    // error names the last of them. See docs/specs/shepherd.md §9.2.
    Result<void> recover(const RecoveryCopy& copy);
    // What saving would write.
    Result<std::string> text() const;

    // --- Prefabs ---

    bool isPrefab() const { return shown_ != 0; }
    // Shows a prefab, or the scene again. Changes that are not saved stay in memory.
    Result<void> openPrefab(const std::string& path);
    Result<void> closePrefab();
    // Goes back to what is saved, and forgets the commands of the prefab that is shown.
    Result<void> discardPrefab();
    // A number for what is shown: 0 for the scene, and another one for each prefab.
    int page() const { return pages_[shown_].id; }
    // The scene, no matter what is shown.
    const std::string& scenePath() const { return pages_.front().path; }
    Result<std::string> sceneText() const { return corgi::writeScene(worldOf(pages_.front()).scene()); }
    // Every open file that has unsaved changes. A new scene has an empty path.
    std::vector<std::string> unsavedPaths() const;
    // The current text of an open file. Empty if this one is not open.
    std::optional<std::string> openText(const std::string& path) const;
    // Brings instances up to date with their prefabs. Called after another program changed files.
    void updateInstances();
    // Changes with every command, and with everything else that can change objects.
    std::uint64_t revision() const { return revision_; }

    // Whether another program changed the file since it was opened or saved. Reads the file only if its size or time
    // differ, so this can be called often.
    bool isChangedOnDisk();
    // The answers to that: opens the new file, or keeps the open version, which then has unsaved changes.
    Result<void> reload();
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

    // An open file. Its world is here while another one is shown.
    struct Page {
        int id = 0;
        std::string path;
        // The file as it was last read or written.
        std::string fileText{};
        std::optional<newfoundland::FileStamp> fileStamp{};
        std::unique_ptr<corgi::World> world{};
    };

    corgi::World& worldOf(const Page& page) const { return page.world ? *page.world : world(); }
    // Closes all prefabs.
    void replaced(std::string path);
    void remember(Page& page, std::string text);
    // The same with the current text of the file, whatever it is.
    void rememberFile(Page& page);
    void show(std::size_t index);
    Result<void> showPage(int id);
    // Shows the file that a command belongs to.
    Result<void> showFor(const Command* command);
    // Reads the file of a prefab.
    Result<void> loadPrefab(Page& page, corgi::World& world);
    // Whether the file of a page is still the one that was read or written.
    bool isUpToDate(Page& page);
    Result<void> apply(const Command& command, bool forward);
    Result<void> applyObjects(std::span<const ObjectPatch> patches, bool forward);
    Result<void> applyTiles(std::span<const TilePatch> patches, bool forward);
    Result<void> applyFiles(const Command& command, bool forward);
    // Renamed layers get their current names.
    void renameLayers();
    Result<std::string> filePath(const std::string& path) const;

    Engine& engine_;
    std::vector<Page> pages_;  // the scene is the first
    std::size_t shown_ = 0;
    int lastPage_ = 0;
    std::uint64_t revision_ = 0;
    History history_;
    std::function<void(const labrador::FileChanges&)> listener_;
    bool editing_ = false;
};

}  // namespace mutt::shepherd
