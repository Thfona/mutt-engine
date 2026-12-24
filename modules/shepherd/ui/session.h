#pragma once

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "gui.h"
#include "mutt/beagle/profiler.h"
#include "mutt/shepherd/command.h"
#include "mutt/shepherd/document.h"
#include "mutt/shepherd/game_platform.h"
#include "mutt/shepherd/play_session.h"
#include "mutt/shepherd/prefab_commands.h"
#include "mutt/shepherd/project_files.h"
#include "mutt/shepherd/run_editor.h"
#include "mutt/shepherd/selection.h"
#include "mutt/shepherd/tile_tools.h"
#include "mutt/shepherd/transform_tool.h"

namespace mutt::shepherd::ui {

// A short message in the corner of the window. Problems stay until they are clicked.
struct Notice {
    std::string text;
    bool problem = false;
    double shownAt = -1.0;  // seconds, set when it is drawn first
};

class Notices {
public:
    void inform(std::string text) { list_.push_back({std::move(text)}); }
    void warn(std::string text);
    // Returns whether it worked.
    bool check(const Result<void>& result);
    void draw();
    const std::vector<Notice>& list() const { return list_; }

private:
    std::vector<Notice> list_;
};

// The open project, and everything that the panels share.
class Session {
public:
    // The devices must outlive the session.
    static Result<std::unique_ptr<Session>> open(newfoundland::Platform& platform, dalmatian::GpuDevice& gpu,
                                                 const std::string& folder, const EditorHost& host, Notices& notices);
    ~Session();
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;

    newfoundland::Platform& platform() const { return platform_; }
    Engine& engine() const { return *engine_; }
    Document& document() const { return *document_; }
    // What the panels show: the running game, or else the open scene.
    const SceneObjects& objects() const { return play_ ? static_cast<const SceneObjects&>(*play_) : *document_; }
    Notices& notices() const { return notices_; }
    // What the game adds to its editor.
    const PropertyControls& customControls() const { return customControls_; }
    // The size of the game's window, which decides how much a camera shows.
    dalmatian::PixelSize windowShape() const { return windowShape_; }
    Selection selection;
    ProjectState state;
    TransformTool tool = TransformTool::Move;

    // --- Playing. Between frames only, because the panels hold on to objects while they are drawn ---

    // The project starts from the files on disk, and otherwise the open scene runs with its unsaved changes.
    void play(bool project);
    void stop();
    // nullptr while no game runs.
    PlaySession* game() const { return play_.get(); }
    // Records frames of the game. A capture that is started before the game begins with it.
    beagle::Profiler profiler;
    // A project that needs modules which this editor lacks cannot be played.
    bool canPlay() const { return engine_->missingModules().empty(); }
    GamePlatform& gamePlatform() const { return *gamePlatform_; }

    // --- One command for as long as the user holds a control ---

    // Makes a change that belongs to the control that is active now. If there is none, the command is complete at the
    // end of the frame.
    void change(const std::string& name, const std::function<void(CommandScope&)>& make);
    // Called after the panels in every frame. Escape gives up the change.
    void endFrame();
    // Before anything else that needs the document.
    void finishChange();
    // Whether a control or a handle is being used, so that no other command can start.
    bool isBusy() const {
        return scope_ != nullptr || draft_.has_value() || drag != nullptr || painting.stroke.has_value();
    }
    // Whether a command of a menu can change the open scene.
    bool canEdit() const { return !isBusy() && !play_; }
    std::unique_ptr<HandleDrag> drag;

    // --- Painting tiles ---

    struct TilePainting {
        // The mouse paints in the Scene view, instead of selecting objects.
        bool on = false;
        TileTool tool = TileTool::Brush;
        TileBlock block{};
        TileLayer layer{};
        std::optional<TileStroke> stroke{};
    };
    TilePainting painting;
    // The active layer. nullptr if painting is off, or if the scene cannot be edited.
    dachshund::Tilemap* paintedMap() const;
    // Gives up a drag and a stroke.
    void cancelMouse();

    // What other programs did to the files of the project. Not while something is being changed.
    void filesChanged(const labrador::FileChanges& changes);

    // --- The same for data in files, such as import settings and project settings ---

    // Shows new data for as long as the user holds a control, and then saves it once. The key says what it is.
    void changeData(const std::string& key, collie::Object data, std::function<Result<void>(collie::Object)> save);
    // The data that is not saved yet. nullptr if there is none for this key.
    const collie::Object* changedData(const std::string& key) const;

    // --- Assets ---

    // Paths of files and folders, such as res://art. An object that is selected afterwards takes their place.
    std::vector<std::string> selectedAssets;
    void selectAssets(std::vector<std::string> paths);
    // The Assets panel selects a file and shows its folder in the next frame.
    std::string revealing;
    // The editor opens this file in the next frame. A line is only for scripts, and needs a command in the preferences.
    struct OpenRequest {
        std::string path;
        int line = 0;
    };
    std::optional<OpenRequest> opening;
    // Shows the scripts that a move has broken, or what went wrong.
    void afterMove(const Result<std::vector<std::string>>& scripts);

    // Stops a script after this time. See docs/specs/husky.md §6.3.
    void setScriptTimeLimit(float seconds);

    // Runs at the end of the frame, because objects must not come or go while a panel goes through them. Dropped if a
    // control or a handle is still being used then.
    void later(std::function<void()> action) { later_.push_back(std::move(action)); }

    // --- Commands of menus and shortcuts, for the selected objects ---

    void createObject(const std::string& name, Id64 parent, const std::vector<std::string_view>& components = {});
    void deleteSelection();
    void duplicateSelection();
    bool copySelection();
    void cutSelection();
    void paste();
    void selectAll();
    void dropSelection();
    void undo();
    void redo();
    // Shows a result of a command that creates objects by selecting them.
    void selectCreated(const Result<std::vector<Id64>>& created);

    // --- Prefabs ---

    // What an instance has in another way than its prefab. Without a change that is still being made.
    const std::vector<corgi::PrefabDifference>& differences(Id64 instance);
    using Differences = std::vector<corgi::PrefabDifference>;
    // Both run at the end of the frame.
    void revert(Id64 instance, Differences differences);
    // The level is an index into prefabPathsOf the differences.
    void apply(Id64 instance, Differences differences, std::size_t level = 0);
    // The prefab that says this about something inside an instance, if it is not the innermost one. Empty otherwise.
    std::string changedIn(Id64 instance, Id64 object, Id64 component, std::string_view property);
    void createPrefabs(const std::vector<Id64>& objects, const std::string& folder);

    // The Hierarchy starts to rename this object.
    Id64 renaming;
    // The Scene view shows the selection in the next frame.
    bool frameSelection = false;

    Result<void> saveState();

private:
    struct Draft {
        std::string key;
        collie::Object data;
        std::function<Result<void>(collie::Object)> save;
        ImGuiID control = 0;
    };
    // Looks at another part of the world when a prefab or the scene takes the place of the other.
    void followPage();
    // Scripts that have a new version.
    void reloadScripts(const labrador::FileChanges& changes);
    void readWindowShape();
    void applyTimeLimit(corgi::World& world) const;
    Session(newfoundland::Platform& platform, Notices& notices)
        : platform_(platform), notices_(notices), gamePlatform_(std::make_unique<GamePlatform>(platform)) {}

    newfoundland::Platform& platform_;
    Notices& notices_;
    std::unique_ptr<GamePlatform> gamePlatform_;
    std::unique_ptr<Engine> engine_;
    std::vector<std::unique_ptr<EditorModule>> editorModules_;
    PropertyControls customControls_;
    std::unique_ptr<Document> document_;
    std::unique_ptr<PlaySession> play_;
    std::string textBeforePlaying_;
    dalmatian::PixelSize windowShape_{1280, 720};
    std::unique_ptr<CommandScope> scope_;
    ImGuiID scopeControl_ = 0;
    std::optional<Draft> draft_;
    float scriptTimeLimit_ = 5.0f;
    std::vector<std::function<void()>> later_;
    struct View {
        Vec2 position;
        float height = 0.0f;
    };
    int page_ = 0;
    std::map<int, View> views_;  // of the files that are not shown
    struct KnownDifferences {
        std::uint64_t revision = 0;
        std::vector<corgi::PrefabDifference> list;
        std::vector<corgi::InsideChange> inside;
    };
    std::map<Id64, KnownDifferences> differences_;
};

}  // namespace mutt::shepherd::ui
