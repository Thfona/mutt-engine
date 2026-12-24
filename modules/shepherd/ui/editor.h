#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>

#include "mutt/shepherd/recovery.h"
#include "panels.h"
#include "start_screen.h"

namespace mutt::shepherd::ui {

struct EditorOptions {
    // For recent projects and the panel layout.
    std::string userFolder;
    // Opened at once if it is not empty.
    std::string project{};
    EditorHost host{};
    TextureLookup textures{};
};

// The whole user interface, without the window and the GPU behind it, so that tests can use it as well.
// Dear ImGui must have a context.
class Editor {
public:
    // The devices must outlive the editor.
    Editor(newfoundland::Platform& platform, newfoundland::WindowId window, dalmatian::GpuDevice& gpu,
           EditorOptions options);
    ~Editor();
    Editor(const Editor&) = delete;
    Editor& operator=(const Editor&) = delete;

    // Builds one frame from the events of the platform. Between ImGui::NewFrame and ImGui::Render.
    void update();
    // Draws what the panels show. Between beginFrame and endFrame of the device only.
    void render();
    // The user wants to quit, and unsaved changes are dealt with.
    bool isFinished() const { return finished_; }

    // nullptr on the start screen.
    Session* session() const { return session_.get(); }
    ScenePanel& scenePanel() { return scene_; }
    AssetPreview& assetPreview() { return preview_; }
    GamePanel& gamePanel() { return game_; }
    ExportWindow& exportWindow() { return exportWindow_; }
    const Notices& notices() const { return notices_; }
    // Called before the editor is destroyed without having finished. Unsaved work is then offered at the next start.
    void keepForRecovery();

private:
    using Action = std::function<void()>;

    void handleEvents();
    void menuBar();
    void shortcuts();
    void playShortcuts();
    void playBar();
    void updateGame();
    void startGame(bool project);
    void stopGame();
    void togglePause();
    // Objects or files.
    void deleteSelected();
    void defaultLayout(ImGuiID dockspace);
    void banner();
    void dialogs();
    void unsavedDialog();
    void recoveryDialog();
    void updateRecovery();
    void recover();
    void lockedDialog();
    void changedOnDiskDialog();
    void openSceneDialog();
    void findAssetDialog();
    void saveSceneDialog();
    void updateTitle();
    void saveLayout();

    void openProject(const std::string& folder, bool evenIfLocked = false);
    void closeProject();
    void newScene();
    void openScene(const std::string& path);
    // A scene in the editor, and other files in the program for them.
    void openAsset(const Session::OpenRequest& request);
    // Runs the action once unsaved changes are saved or given up. Not at all if the user cancels.
    void whenSaved(Action action);
    // The same for the prefab that is open, if there is one.
    void whenPrefabSaved(Action action);
    void saveAll(Action then);
    void prefabBar();
    // Asks for a name first if there is none. The action runs after the scene was saved.
    void save(Action then = {});
    void saveAs(Action then = {});

    newfoundland::Platform& platform_;
    newfoundland::WindowId window_;
    dalmatian::GpuDevice& gpu_;
    EditorOptions options_;
    Notices notices_;
    RecentProjects recent_;
    StartScreen start_;
    // Destroyed after everything that uses the project.
    std::unique_ptr<newfoundland::FileLock> lock_;
    std::unique_ptr<Session> session_;
    // Only with the lock of the project.
    std::optional<RecoveryFile> recovery_;
    // What the last session left, until the user has decided.
    std::optional<RecoveryCopy> recovered_;
    std::uint64_t lastRecovery_ = 0;
    std::vector<std::string> unsavedBefore_;
    HierarchyPanel hierarchy_;
    ScenePanel scene_;
    AssetPreview preview_;
    GamePanel game_;
    LogPanel logPanel_;
    AssetsPanel assetsPanel_;
    StatsPanel statsPanel_;
    TilesPanel tilesPanel_;
    AnimationPanel animationPanel_;
    StringsWindow stringsWindow_;
    std::uint64_t lastFrame_ = 0;
    // Of the editor without the game.
    beagle::Statistics statistics_;
    ProjectSettingsWindow projectSettings_;
    ExportWindow exportWindow_;
    PreferencesWindow preferencesWindow_;
    Preferences preferences_;
    std::shared_ptr<LogHistory> log_ = std::make_shared<LogHistory>();
    std::uint64_t lastGameFrame_ = 0;
    bool windowFocused_ = true;
    InspectorPanel inspector_;

    // Projects and scenes change between frames only.
    Action next_;
    Action afterSaving_;       // of the unsaved changes dialog
    bool leavingPrefab_ = false;  // that dialog is only about the open prefab
    Action afterNaming_;       // of the save dialog
    std::string lockedFolder_;
    const char* openDialog_ = nullptr;
    std::string search_;
    int found_ = 0;            // the marked line of the search for assets
    std::string scenePath_;
    std::string problem_;
    std::string title_;
    std::uint64_t lastDiskCheck_ = 0;
    int saveIn_ = 0;           // frames until a scene is saved, so that a text field can hand over its text first
    bool openedScene_ = false;
    bool resetLayout_ = false;
    int arranging_ = 0;        // frames until the panels of a new layout have their places
    bool finished_ = false;
};

}  // namespace mutt::shepherd::ui
