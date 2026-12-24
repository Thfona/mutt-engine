#include "editor.h"

#include <algorithm>
#include <chrono>
#include <ctime>
#include <format>
#include <utility>

#include "imgui_internal.h"
#include "mutt/beagle/log.h"
#include "mutt/engine/engine.h"
#include "mutt/labrador/asset_manager.h"

namespace mutt::shepherd::ui {
namespace {

using newfoundland::joinPath;

constexpr const char* layoutFile = "editor-layout.ini";
constexpr const char* unsaved = "Unsaved changes";
constexpr const char* recoverTitle = "Recover unsaved work";
constexpr const char* locked = "Project in use";
constexpr const char* changedOnDisk = "Scene changed on disk";
constexpr const char* openSceneTitle = "Open scene";
constexpr const char* saveSceneTitle = "Save scene as";
constexpr const char* findAssetTitle = "Find asset";

}  // namespace

Editor::Editor(newfoundland::Platform& platform, newfoundland::WindowId window, dalmatian::GpuDevice& gpu,
               EditorOptions options)
    : platform_(platform),
      window_(window),
      gpu_(gpu),
      options_(std::move(options)),
      start_(platform, window),
      scene_(gpu),
      preview_(platform, gpu),
      game_(gpu) {
    beagle::logger().addSink(log_);
    recent_.load(platform_.files(), options_.userFolder);
    preferences_ = loadPreferences(platform_.files(), options_.userFolder);
    ImGui::GetIO().IniFilename = nullptr;
    if (const auto layout = platform_.files().readText(joinPath(options_.userFolder, layoutFile))) {
        ImGui::LoadIniSettingsFromMemory(layout->c_str(), layout->size());
        // A layout from an older version has no place for panels that are new.
        for (const char* panel : {"Hierarchy", "Scene", "Game", "Inspector", "Log", "Assets", "Stats", "Tiles", "Animation"}) {
            resetLayout_ = resetLayout_ || layout->find(std::format("[Window][{}]", panel)) == std::string::npos;
        }
    }
    if (!options_.project.empty()) {
        next_ = [this] { openProject(options_.project); };
    }
}

Editor::~Editor() {
    closeProject();
    saveLayout();
    beagle::logger().removeSink(log_.get());
}

void Editor::saveLayout() {
    std::size_t size = 0;
    const char* text = ImGui::SaveIniSettingsToMemory(&size);
    ImGui::GetIO().WantSaveIniSettings = false;
    if (const auto saved = platform_.files().writeAtomic(joinPath(options_.userFolder, layoutFile),
                                                         std::string_view(text, size));
        !saved) {
        MUTT_LOG_WARN("shepherd", "{}", saved.error().text());
    }
}

// --- Projects and scenes ---

void Editor::closeProject() {
    if (session_) {
        session_->stop();
        session_->finishChange();
        session_->cancelMouse();
        notices_.check(session_->saveState());
        assetsPanel_ = {};  // it holds images of the project
        tilesPanel_ = {};
        animationPanel_ = {};
        preview_.clear();
        projectSettings_ = {};
        stringsWindow_ = {};
        exportWindow_ = {};
        statsPanel_ = {};
        // Until the user has decided about them, the copies of the last session stay.
        if (recovery_ && !recovered_) {
            notices_.check(recovery_->remove());
        }
        session_.reset();
    }
    recovery_.reset();
    recovered_.reset();
    lock_.reset();
}

// --- Recovery ---

namespace {

std::int64_t secondsSince1970() {
    return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}

std::string localTime(std::int64_t seconds) {
    const auto time = static_cast<std::time_t>(seconds);
    std::tm parts{};
#ifdef _WIN32
    localtime_s(&parts, &time);
#else
    localtime_r(&time, &parts);
#endif
    return std::format("{:04}-{:02}-{:02} {:02}:{:02}", parts.tm_year + 1900, parts.tm_mon + 1, parts.tm_mday,
                       parts.tm_hour, parts.tm_min);
}

}  // namespace

void Editor::updateRecovery() {
    if (!recovery_ || recovered_ || session_->isBusy()) {
        return;
    }
    const std::uint64_t now = platform_.ticksNs();
    std::vector<std::string> unsavedNow = session_->document().unsavedPaths();
    // What was saved needs no copy any more.
    const bool saved = std::ranges::any_of(unsavedBefore_, [&](const std::string& path) {
        return std::ranges::find(unsavedNow, path) == unsavedNow.end();
    });
    const bool due = preferences_.recoveryInterval > 0.0f &&
                     static_cast<double>(now - lastRecovery_) * 1e-9 >= preferences_.recoveryInterval;
    if (!saved && !due) {
        return;
    }
    lastRecovery_ = now;
    unsavedBefore_ = std::move(unsavedNow);
    if (const auto written = recovery_->write(session_->document(), secondsSince1970()); !written) {
        beagle::logger().writeRepeating("shepherd.recovery", beagle::Severity::Warning, "shepherd",
                                        "unsaved work could not be copied: " + written.error().text());
    }
}

void Editor::keepForRecovery() {
    // In the middle of a change, the last copy is the better one.
    if (session_ && recovery_ && !recovered_ && !session_->isBusy()) {
        notices_.check(recovery_->write(session_->document(), secondsSince1970()));
    }
    recovery_.reset();
}

void Editor::recover() {
    session_->selection.clear();
    if (!notices_.check(session_->document().recover(*recovered_))) {
        if (const auto aside = recovery_->setAside()) {
            notices_.warn("The copies are kept in " + *aside);
        }
    }
    recovered_.reset();
    lastRecovery_ = 0;
}

void Editor::recoveryDialog() {
    if (!beginDialog(recoverTitle)) {
        return;
    }
    std::string text = "The editor did not close this project the last time. It has copies of unsaved work:\n";
    for (const RecoveryCopy::File& file : recovered_->files) {
        text += std::format("\n{} ({})", file.path.empty() ? "New scene" : file.path, localTime(file.time));
    }
    dialogText(text + "\n\nOpening them changes no file until you save.");
    if (dialogButton("Open")) {
        ImGui::CloseCurrentPopup();
        next_ = [this] { recover(); };
    }
    if (dialogButton("Discard")) {
        ImGui::CloseCurrentPopup();
        notices_.check(recovery_->remove());
        recovered_.reset();
    }
    ImGui::EndPopup();
}

void Editor::openProject(const std::string& folder, bool evenIfLocked) {
    closeProject();
    auto lock = lockProject(platform_.files(), folder);
    if (lock) {
        lock_ = std::move(lock).value();
    } else if (lock.error().code() == ErrorCode::Unavailable && !evenIfLocked) {
        lockedFolder_ = folder;
        openDialog_ = locked;
        return;
    }
    auto opened = Session::open(platform_, gpu_, folder, options_.host, notices_);
    if (!opened) {
        lock_.reset();
        notices_.warn(opened.error().text());
        return;
    }
    session_ = std::move(opened).value();
    session_->setScriptTimeLimit(preferences_.scriptTimeLimit);
    unsavedBefore_.clear();
    lastRecovery_ = platform_.ticksNs();
    if (lock_) {
        recovery_.emplace(platform_.files(), folder);
        if (auto left = recovery_->read()) {
            recovered_ = std::move(left).value();
            openDialog_ = recovered_ ? recoverTitle : openDialog_;
        } else {
            const auto aside = recovery_->setAside();
            notices_.warn(std::format("Unsaved work of the last session could not be read: {}\nIt is kept in {}",
                                      left.error().text(), aside ? *aside : "its place"));
        }
    }
    hierarchy_ = {};
    inspector_ = {};
    recent_.add({session_->engine().project().name, folder});
    notices_.check(recent_.save(platform_.files(), options_.userFolder));
}

void Editor::newScene() {
    session_->stop();
    session_->finishChange();
    session_->selection.clear();
    session_->document().create();
}

void Editor::openScene(const std::string& path) {
    session_->stop();
    session_->finishChange();
    if (notices_.check(session_->document().open(path))) {
        session_->selection.clear();
    }
}

void Editor::openAsset(const Session::OpenRequest& request) {
    const std::string type = session_->engine().assets().typeOf(request.path);
    const std::string file =
        joinPath(session_->engine().project().folder, request.path.substr(std::string_view("res://").size()));
    if (type == "Scene") {
        const Document& document = session_->document();
        if (request.path != document.scenePath()) {
            whenSaved([this, path = request.path] { openScene(path); });
        } else if (document.isPrefab()) {
            whenPrefabSaved([this] { notices_.check(session_->document().closePrefab()); });
        }
    } else if (type == corgi::PrefabAsset::assetTypeName) {
        if (request.path != session_->document().path()) {
            whenPrefabSaved([this, path = request.path] {
                session_->stop();
                session_->finishChange();
                notices_.check(session_->document().openPrefab(path));
            });
        }
    } else if (isCode(type) && !preferences_.scriptCommand.empty()) {
        notices_.check(platform_.runCommand(commandFor(preferences_.scriptCommand, file, request.line)));
    } else if ((isCode(type) && request.line == 0) || type == "Texture" || type == "Font") {
        notices_.check(platform_.openExternally(file));
    } else if (type == dachshund::Tileset::assetTypeName) {
        tilesPanel_.show(request.path);
        ImGui::SetWindowFocus("Tiles");
    } else if (type == basset::AudioClip::assetTypeName) {
        preview_.play(*session_, request.path);
    } else if (type == poodle::Clip::assetTypeName || type == poodle::AnimationStates::assetTypeName) {
        animationPanel_.show(request.path);
        ImGui::SetWindowFocus("Animation");
    } else if (type == papillon::StringTable::assetTypeName) {
        stringsWindow_.show(request.path);
    }
}

void Editor::whenSaved(Action action) {
    if (session_) {
        session_->finishChange();
    }
    if (!session_ || session_->document().unsavedPaths().empty()) {
        next_ = std::move(action);
        return;
    }
    leavingPrefab_ = false;
    afterSaving_ = std::move(action);
    openDialog_ = unsaved;
}

void Editor::whenPrefabSaved(Action action) {
    session_->finishChange();
    if (!session_->document().isPrefab() || !session_->document().isChanged()) {
        next_ = std::move(action);
        return;
    }
    leavingPrefab_ = true;
    afterSaving_ = std::move(action);
    openDialog_ = unsaved;
}

void Editor::saveAll(Action then) {
    Document& document = session_->document();
    for (const std::string& path : document.unsavedPaths()) {
        if (path.ends_with(".prefab") && (!notices_.check(document.openPrefab(path)) || !notices_.check(document.save()))) {
            return;
        }
    }
    if (document.unsavedPaths().empty()) {
        next_ = std::move(then);
    } else if (notices_.check(document.closePrefab())) {
        save(std::move(then));
    }
}

void Editor::prefabBar() {
    const Document& document = session_->document();
    if (!document.isPrefab()) {
        return;
    }
    const float height = ImGui::GetFrameHeight() + ImGui::GetStyle().WindowPadding.y;
    const ImVec4 color = ImGui::ColorConvertU32ToFloat4(Colors::prefab);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, {color.x * 0.3f, color.y * 0.3f, color.z * 0.3f, 1.0f});
    if (ImGui::BeginViewportSideBar("##prefab", ImGui::GetMainViewport(), ImGuiDir_Up, height,
                                    ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings)) {
        if (ImGui::Button("Back to scene")) {
            whenPrefabSaved([this] { notices_.check(session_->document().closePrefab()); });
        }
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::Text("Editing the prefab %s. Saving it changes all of its instances.", document.path().c_str());
    }
    ImGui::End();
    ImGui::PopStyleColor();
}

void Editor::save(Action then) {
    session_->finishChange();
    if (session_->document().path().empty()) {
        saveAs(std::move(then));
    } else if (notices_.check(session_->document().save()) && then) {
        next_ = std::move(then);
    }
}

void Editor::saveAs(Action then) {
    afterNaming_ = std::move(then);
    const std::string& path = session_->document().path();
    scenePath_ = path.empty() ? "scenes/new.scene" : path.substr(std::string_view("res://").size());
    problem_.clear();
    openDialog_ = saveSceneTitle;
}

// --- Playing ---

void Editor::startGame(bool project) {
    session_->later([this, project] {
        session_->play(project);
        if (session_->game()) {
            lastGameFrame_ = platform_.ticksNs();
            game_.focus();
        }
    });
}

void Editor::stopGame() {
    session_->finishChange();
    next_ = [this] {
        const bool wasFocused = game_.isFocused();
        session_->stop();
        if (wasFocused) {
            ImGui::SetWindowFocus("Scene");
        }
    };
}

void Editor::togglePause() {
    session_->game()->setSuspended(!session_->game()->isSuspended());
}

void Editor::updateGame() {
    PlaySession* game = session_->game();
    const std::uint64_t now = platform_.ticksNs();
    const double elapsed = static_cast<double>(now - lastGameFrame_) * 1e-9;
    lastGameFrame_ = now;
    session_->gamePlatform().route({.focused = game && game_.isFocused() && windowFocused_,
                                    .hovered = game_.isHovered(),
                                    .running = game && !game->isSuspended()});
    if (game && !game->update(elapsed)) {
        session_->finishChange();
        session_->stop();
    }
}

void Editor::playShortcuts() {
    const auto pressed = [](ImGuiKeyChord chord) { return ImGui::IsKeyChordPressed(chord); };
    if (pressed(ImGuiKey_F5) && !session_->game() && session_->canPlay()) {
        startGame(false);
    } else if (pressed(ImGuiMod_Shift | ImGuiKey_F5) && !session_->game() && session_->canPlay()) {
        startGame(true);
    } else if (session_->game() && pressed(ImGuiKey_F6)) {
        togglePause();
    } else if (session_->game() && pressed(ImGuiKey_F7)) {
        session_->game()->step();
    } else if (session_->game() && pressed(ImGuiMod_Shift | ImGuiKey_Escape)) {
        stopGame();
    }
}

void Editor::playBar() {
    const PlaySession* game = session_->game();
    const bool paused = game && game->isSuspended();
    const ImVec4 color = paused ? Colors::paused : Colors::playing;
    if (game) {
        ImGui::PushStyleColor(ImGuiCol_WindowBg, {color.x * 0.45f, color.y * 0.45f, color.z * 0.45f, 1.0f});
    }
    const ImGuiStyle& style = ImGui::GetStyle();
    const float height = ImGui::GetFrameHeight() + style.WindowPadding.y;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {style.WindowPadding.x, style.WindowPadding.y * 0.5f});
    const bool open = ImGui::BeginViewportSideBar("##play", ImGui::GetMainViewport(), ImGuiDir_Up, height,
                                                  ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PopStyleVar();
    if (open) {
        const auto button = [](const char* label, bool enabled, const char* tooltip) {
            ImGui::BeginDisabled(!enabled);
            const bool pressed = ImGui::Button(label);
            ImGui::EndDisabled();
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled)) {
                ImGui::SetTooltip("%s", tooltip);
            }
            ImGui::SameLine();
            return pressed;
        };
        const bool canStart = !game && session_->canPlay();
        const bool lacksModules = !session_->canPlay();
        const char* lacking = "This editor was built without the modules of the project.";
        if (button("Play scene", canStart, lacksModules ? lacking : "Run the open scene (F5)")) {
            startGame(false);
        }
        if (button("Play project", canStart,
                   lacksModules ? lacking : "Run the project from its first scene, as it is on disk (Shift+F5)")) {
            startGame(true);
        }
        if (button(paused ? "Resume###pause" : "Pause###pause", game != nullptr, "Stop or continue the time (F6)")) {
            togglePause();
        }
        if (button("Step", paused, "Run one step while paused (F7)")) {
            session_->game()->step();
        }
        if (button("Stop", game != nullptr, "End the game (Shift+Escape)")) {
            stopGame();
        }
        if (game) {
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(paused ? "Paused. Changes are lost when the game stops."
                                          : "Playing. Changes are lost when the game stops.");
        }
    }
    ImGui::End();
    if (game) {
        ImGui::PopStyleColor();
        const ImGuiViewport& viewport = *ImGui::GetMainViewport();
        const ImVec2 end{viewport.Pos.x + viewport.Size.x, viewport.Pos.y + viewport.Size.y};
        ImGui::GetForegroundDrawList()->AddRect(viewport.Pos, end, ImGui::GetColorU32(color), 0.0f,
                                                std::max(2.0f, ImGui::GetFontSize() * 0.15f));
    }
}

// --- Frame ---

void Editor::handleEvents() {
    for (const auto& event : platform_.events()) {
        if (std::holds_alternative<newfoundland::QuitEvent>(event)) {
            whenSaved([this] { finished_ = true; });
        } else if (const auto* focus = std::get_if<newfoundland::WindowFocusEvent>(&event)) {
            windowFocused_ = focus->focused;
            if (focus->focused) {
                // The user probably comes back from another program that has changed files.
                lastDiskCheck_ = 0;
            }
        } else if (const auto* chosen = std::get_if<newfoundland::FolderChosenEvent>(&event)) {
            if (session_) {
                exportWindow_.folderChosen(*session_, *chosen);
            }
            start_.folderChosen(*chosen);
        } else if (const auto* file = std::get_if<newfoundland::FileChosenEvent>(&event)) {
            assetsPanel_.fileChosen(*file);
        } else if (const auto* dropped = std::get_if<newfoundland::FilesDroppedEvent>(&event); dropped && session_) {
            session_->later([this, paths = dropped->paths] {
                assetsPanel_.import(*session_, paths);
                ImGui::SetWindowFocus("Assets");
            });
        }
    }
    // Looking at the file is cheap, but there is no need to do it in every frame.
    constexpr std::uint64_t second = 1'000'000'000;
    const std::uint64_t now = platform_.ticksNs();
    if (session_ && !openDialog_ && !ImGui::IsPopupOpen(changedOnDisk) &&
        !session_->isBusy()) {
        const bool due = now - lastDiskCheck_ >= second;
        // The folder is read in the background. That takes less than a second, unless the project is huge.
        if (const auto changes = session_->engine().assets().finishUpdate(due)) {
            session_->filesChanged(*changes);
        }
        if (due) {
            lastDiskCheck_ = now;
            session_->engine().assets().startUpdate();
            // While a game runs, the scene cannot be exchanged. The question comes when it has stopped.
            if (!session_->game() && session_->document().isChangedOnDisk()) {
                openDialog_ = changedOnDisk;
            }
        }
    }
}

void Editor::update() {
    statistics_.endFrame();
    const beagle::StatisticsScope scope(&statistics_);
    MUTT_STAT_TIME("shepherd/frame");
    if (const Action action = std::exchange(next_, {})) {
        action();
    }
    handleEvents();
    if (!session_) {
        const std::size_t before = recent_.list().size();
        const auto chosen = start_.draw(recent_);
        if (recent_.list().size() != before) {
            notices_.check(recent_.save(platform_.files(), options_.userFolder));
        }
        if (chosen) {
            next_ = [this, folder = *chosen] { openProject(folder); };
        }
    } else {
        updateGame();
        menuBar();
        playBar();
        banner();
        prefabBar();
        const ImGuiID dockspace = ImGui::DockSpaceOverViewport(ImGui::GetID("Dockspace"));
        if (std::exchange(resetLayout_, false) || ImGui::DockBuilderGetNode(dockspace)->IsLeafNode()) {
            defaultLayout(dockspace);
            arranging_ = 3;
        }
        hierarchy_.draw(*session_);
        inspector_.draw(*session_, options_.textures, preview_);
        tilesPanel_.draw(*session_, options_.textures, !game_.isFocused() && !openDialog_);
        scene_.draw(*session_, options_.textures);
        game_.draw(*session_, options_.textures);
        assetsPanel_.draw(*session_, options_.textures);
        logPanel_.draw(*session_, *log_);
        const std::uint64_t now = platform_.ticksNs();
        const double elapsed = static_cast<double>(now - std::exchange(lastFrame_, now)) * 1e-9;
        preview_.update(elapsed);
        animationPanel_.draw(*session_, options_.textures, std::min(elapsed, 0.25));
        statsPanel_.draw(*session_, statistics_);
        // Dear ImGui makes the tabs over the next frames. It would show and use the ones that were drawn last.
        if (arranging_ > 0) {
            --arranging_;
            ImGui::SetWindowFocus("Scene");
            for (const char* panel : {"Scene", "Assets", "Inspector"}) {
                const ImGuiWindow* window = ImGui::FindWindowByName(panel);
                if (window && window->DockNode && window->DockNode->TabBar) {
                    window->DockNode->TabBar->NextSelectedTabId = window->TabId;
                }
            }
        }
        projectSettings_.draw(*session_);
        stringsWindow_.draw(*session_);
        if (exportWindow_.draw(*session_)) {
            whenSaved([this] { exportWindow_.start(*session_, options_.host); });
        }
        if (std::exchange(exportWindow_.openSettings, false)) {
            projectSettings_.show("Export");
        }
        if (preferencesWindow_.draw(preferences_)) {
            notices_.check(savePreferences(platform_.files(), options_.userFolder, preferences_));
            session_->setScriptTimeLimit(preferences_.scriptTimeLimit);
        }
        if (const auto request = std::exchange(session_->opening, std::nullopt)) {
            openAsset(*request);
        }
        shortcuts();
        session_->endFrame();
        updateRecovery();
        if (saveIn_ > 0 && --saveIn_ == 0) {
            save();
        }
    }
    if (const auto chosen = start_.drawDialogs()) {
        whenSaved([this, folder = *chosen] { openProject(folder); });
    }
    dialogs();
    notices_.draw();
    updateTitle();
    if (ImGui::GetIO().WantSaveIniSettings) {
        saveLayout();
    }
}

void Editor::render() {
    const beagle::StatisticsScope scope(&statistics_);
    MUTT_STAT_TIME("shepherd/frame");
    if (session_) {
        game_.render(*session_);
        if (const auto drawn = preview_.render(*session_); !drawn) {
            beagle::logger().writeRepeating("shepherd.preview", beagle::Severity::Error, "shepherd", drawn.error().text());
        }
        if (const auto drawn = scene_.render(*session_); !drawn) {
            beagle::logger().writeRepeating("shepherd.draw", beagle::Severity::Error, "shepherd", drawn.error().text());
        }
    }
}

void Editor::defaultLayout(ImGuiID dockspace) {
    ImGui::DockBuilderRemoveNodeChildNodes(dockspace);
    ImGui::DockBuilderSetNodeSize(dockspace, ImGui::GetMainViewport()->WorkSize);
    ImGuiID center = dockspace;
    const ImGuiID right = ImGui::DockBuilderSplitNode(center, ImGuiDir_Right, 0.25f, nullptr, &center);
    const ImGuiID bottom = ImGui::DockBuilderSplitNode(center, ImGuiDir_Down, 0.27f, nullptr, &center);
    const ImGuiID left = ImGui::DockBuilderSplitNode(center, ImGuiDir_Left, 0.22f, nullptr, &center);
    // Below the Hierarchy and the Scene view, but not below the Inspector.
    ImGui::DockBuilderDockWindow("Hierarchy", left);
    ImGui::DockBuilderDockWindow("Scene", center);
    ImGui::DockBuilderDockWindow("Game", center);
    ImGui::DockBuilderDockWindow("Assets", bottom);
    ImGui::DockBuilderDockWindow("Log", bottom);
    ImGui::DockBuilderDockWindow("Animation", bottom);
    ImGui::DockBuilderDockWindow("Stats", bottom);
    ImGui::DockBuilderDockWindow("Inspector", right);
    ImGui::DockBuilderDockWindow("Tiles", right);
    ImGui::DockBuilderFinish(dockspace);
}

void Editor::banner() {
    const std::vector<std::string> missing = session_->engine().missingModules();
    if (missing.empty()) {
        return;
    }
    std::string names;
    for (const std::string& name : missing) {
        names += (names.empty() ? "" : ", ") + name;
    }
    const float height = ImGui::GetFrameHeight() + ImGui::GetStyle().WindowPadding.y;
    if (ImGui::BeginViewportSideBar("##banner", ImGui::GetMainViewport(), ImGuiDir_Up, height,
                                    ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings)) {
        warningIcon("The game's own editor has these modules.");
        ImGui::SameLine();
        ImGui::Text("This editor was built without the modules of this project: %s. Their components are kept, but "
                    "cannot be edited.", names.c_str());
    }
    ImGui::End();
}

void Editor::menuBar() {
    if (!ImGui::BeginMainMenuBar()) {
        return;
    }
    Session& session = *session_;
    const History& history = session.document().history();
    // The open scene stays as it is while a game runs.
    const bool playing = session.game() != nullptr;
    if (ImGui::BeginMenu("File")) {
        if (ImGui::MenuItem("New scene", "Ctrl+N")) {
            whenSaved([this] { newScene(); });
        }
        if (ImGui::MenuItem("Open scene...", "Ctrl+O")) {
            openDialog_ = openSceneTitle;
        }
        const bool prefab = session.document().isPrefab();
        if (ImGui::MenuItem(prefab ? "Save prefab###save" : "Save scene###save", "Ctrl+S")) {
            save();
        }
        if (ImGui::MenuItem("Save scene as...", nullptr, false, !prefab)) {
            saveAs();
        }
        ImGui::Separator();
        if (ImGui::MenuItem("New project...")) {
            start_.askToCreate();
        }
        if (ImGui::MenuItem("Open project...")) {
            start_.askToOpen();
        }
        if (ImGui::MenuItem("Close project")) {
            whenSaved([this] { closeProject(); });
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Quit")) {
            whenSaved([this] { finished_ = true; });
        }
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Edit")) {
        const std::string undo = history.nextUndo() ? "Undo " + history.nextUndo()->name : "Undo";
        const std::string redo = history.nextRedo() ? "Redo " + history.nextRedo()->name : "Redo";
        if (ImGui::MenuItem((undo + "###undo").c_str(), "Ctrl+Z", false,
                            history.nextUndo() && (!playing || !history.nextUndo()->changesScene()))) {
            session.later([&session] { session.undo(); });
        }
        if (ImGui::MenuItem((redo + "###redo").c_str(), "Ctrl+Y", false,
                            history.nextRedo() && (!playing || !history.nextRedo()->changesScene()))) {
            session.later([&session] { session.redo(); });
        }
        ImGui::Separator();
        const bool any = !session.selection.existing(session.objects()).empty();
        const bool files = !session.selectedAssets.empty();
        if (ImGui::MenuItem("Cut", "Ctrl+X", false, any && !playing)) {
            session.later([&session] { session.cutSelection(); });
        }
        if (ImGui::MenuItem("Copy", "Ctrl+C", false, any && !playing)) {
            session.copySelection();
        }
        if (ImGui::MenuItem("Paste", "Ctrl+V", false, !playing)) {
            session.later([&session] { session.paste(); });
        }
        if (ImGui::MenuItem("Duplicate", "Ctrl+D", false, any && !playing)) {
            session.later([&session] { session.duplicateSelection(); });
        }
        if (ImGui::MenuItem("Delete", "Delete", false, files || (any && !playing))) {
            deleteSelected();
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Select all", "Ctrl+A")) {
            session.selectAll();
        }
        if (ImGui::MenuItem("Show selection", "F", false, any)) {
            session.frameSelection = true;
        }
        if (ImGui::MenuItem("Drop to ground", "End", false, any && !playing)) {
            session.later([&session] { session.dropSelection(); });
        }
        if (ImGui::MenuItem("Find asset...", "Ctrl+P")) {
            openDialog_ = findAssetTitle;
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Project settings...")) {
            projectSettings_.open = true;
            ImGui::SetWindowFocus("Project settings");
        }
        if (ImGui::MenuItem("Preferences...")) {
            preferencesWindow_.open = true;
            ImGui::SetWindowFocus("Preferences");
        }
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Project")) {
        if (ImGui::MenuItem("Strings...")) {
            stringsWindow_.show({});
        }
        if (ImGui::MenuItem("Export...")) {
            exportWindow_.open = true;
            ImGui::SetWindowFocus("Export");
        }
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Play")) {
        const bool canStart = !playing && session.canPlay();
        const bool paused = playing && session.game()->isSuspended();
        if (ImGui::MenuItem("Play scene", "F5", false, canStart)) {
            startGame(false);
        }
        if (ImGui::MenuItem("Play project", "Shift+F5", false, canStart)) {
            startGame(true);
        }
        if (ImGui::MenuItem("Pause", "F6", paused, playing)) {
            togglePause();
        }
        if (ImGui::MenuItem("Step", "F7", false, paused)) {
            session.game()->step();
        }
        if (ImGui::MenuItem("Stop", "Shift+Escape", false, playing)) {
            stopGame();
        }
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Window")) {
        if (ImGui::MenuItem("Reset layout")) {
            resetLayout_ = true;
        }
        ImGui::EndMenu();
    }
    ImGui::EndMainMenuBar();
}

void Editor::shortcuts() {
    if (ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel) || openDialog_) {
        return;
    }
    Session& session = *session_;
    playShortcuts();
    if (game_.isFocused()) {
        return;  // all other keys are for the game
    }
    const auto pressed = [](ImGuiKeyChord chord) { return ImGui::IsKeyChordPressed(chord); };
    if (pressed(ImGuiMod_Ctrl | ImGuiKey_S)) {
        // The text of a field that is being edited belongs to the scene that is saved.
        ImGui::ClearActiveID();
        saveIn_ = 2;
        return;
    }
    // The first of these is a frame late.
    const ImGuiContext& context = *ImGui::GetCurrentContext();
    if (ImGui::GetIO().WantTextInput || (context.ActiveId != 0 && context.ActiveId == context.InputTextState.ID)) {
        return;
    }
    if (pressed(ImGuiMod_Ctrl | ImGuiKey_N)) {
        whenSaved([this] { newScene(); });
    } else if (pressed(ImGuiMod_Ctrl | ImGuiKey_O)) {
        openDialog_ = openSceneTitle;
    } else if (pressed(ImGuiMod_Ctrl | ImGuiKey_Z)) {
        session.later([&session] { session.undo(); });
    } else if (pressed(ImGuiMod_Ctrl | ImGuiKey_Y) || pressed(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Z)) {
        session.later([&session] { session.redo(); });
    } else if (pressed(ImGuiMod_Ctrl | ImGuiKey_C)) {
        session.copySelection();
    } else if (pressed(ImGuiMod_Ctrl | ImGuiKey_X)) {
        session.later([&session] { session.cutSelection(); });
    } else if (pressed(ImGuiMod_Ctrl | ImGuiKey_V)) {
        session.later([&session] { session.paste(); });
    } else if (pressed(ImGuiMod_Ctrl | ImGuiKey_D)) {
        session.later([&session] { session.duplicateSelection(); });
    } else if (pressed(ImGuiMod_Ctrl | ImGuiKey_A)) {
        session.selectAll();
    } else if (pressed(ImGuiMod_Ctrl | ImGuiKey_P)) {
        openDialog_ = findAssetTitle;
    } else if (pressed(ImGuiKey_Delete)) {
        deleteSelected();
    } else if (pressed(ImGuiKey_F2) && !session.selectedAssets.empty()) {
        assetsPanel_.askToRename(session);
    } else if (pressed(ImGuiKey_F2) && !session.game()) {
        const std::vector<Id64> selected = session.selection.existing(session.document());
        session.renaming = selected.empty() ? Id64{} : selected.back();
    } else if (pressed(ImGuiKey_End)) {
        session.later([&session] { session.dropSelection(); });
    } else if (pressed(ImGuiKey_F)) {
        session.frameSelection = true;
    } else if (!session.isBusy()) {
        const std::pair<ImGuiKey, TransformTool> tools[] = {{ImGuiKey_Q, TransformTool::Select},
                                                            {ImGuiKey_W, TransformTool::Move},
                                                            {ImGuiKey_E, TransformTool::Rotate},
                                                            {ImGuiKey_R, TransformTool::Scale}};
        for (const auto& [key, tool] : tools) {
            if (pressed(key)) {
                session.tool = tool;
                session.painting.on = false;
            }
        }
    }
}

void Editor::deleteSelected() {
    if (animationPanel_.wantsDelete()) {
        animationPanel_.deleteFrames(*session_);
    } else if (!session_->selectedAssets.empty()) {
        assetsPanel_.askToDelete(*session_);
    } else {
        session_->later([this] { session_->deleteSelection(); });
    }
}

void Editor::updateTitle() {
    std::string title = "Mutt";
    if (session_) {
        const Document& document = session_->document();
        const std::string& path = document.path();
        title = std::format("{}{} - {} - Mutt", path.empty() ? "New scene" : path.substr(path.find_last_of('/') + 1),
                            document.isChanged() ? "*" : "", session_->engine().project().name);
    }
    if (title != title_) {
        title_ = title;
        platform_.setWindowTitle(window_, title_);
    }
}

// --- Dialogs ---

void Editor::dialogs() {
    if (openDialog_) {
        ImGui::OpenPopup(openDialog_);
        openDialog_ = nullptr;
    }
    lockedDialog();
    if (session_) {
        recoveryDialog();
        unsavedDialog();
        changedOnDiskDialog();
        openSceneDialog();
        findAssetDialog();
        saveSceneDialog();
    }
}

void Editor::unsavedDialog() {
    if (!beginDialog(unsaved)) {
        return;
    }
    const std::vector<std::string> paths = session_->document().unsavedPaths();
    if (leavingPrefab_) {
        dialogText("The prefab has changes that are not saved.");
    } else if (paths.size() <= 1 && !session_->document().isPrefab()) {
        dialogText("The scene has changes that are not saved.");
    } else {
        std::string names;
        for (const std::string& path : paths) {
            names += "\n" + (path.empty() ? std::string("New scene") : path);
        }
        dialogText("These files have changes that are not saved:" + names);
    }
    if (dialogButton("Save")) {
        ImGui::CloseCurrentPopup();
        Action then = std::exchange(afterSaving_, {});
        leavingPrefab_ ? save(std::move(then)) : saveAll(std::move(then));
    }
    if (dialogButton("Discard")) {
        ImGui::CloseCurrentPopup();
        next_ = std::exchange(afterSaving_, {});
        if (leavingPrefab_) {
            next_ = [this, then = std::move(next_)] {
                if (notices_.check(session_->document().discardPrefab())) {
                    then();
                }
            };
        }
    }
    if (dialogButton("Cancel") || escape()) {
        ImGui::CloseCurrentPopup();
        afterSaving_ = {};
    }
    ImGui::EndPopup();
}

void Editor::lockedDialog() {
    if (!beginDialog(locked)) {
        return;
    }
    dialogText("Another copy of the editor has this project open. If both save, one loses its changes.");
    if (dialogButton("Open anyway")) {
        ImGui::CloseCurrentPopup();
        next_ = [this] { openProject(lockedFolder_, true); };
    }
    if (dialogButton("Cancel") || escape()) {
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

void Editor::changedOnDiskDialog() {
    if (!beginDialog(changedOnDisk)) {
        return;
    }
    dialogText(std::format("Another program changed {}.{}", session_->document().path(),
                           session_->document().isChanged() ? " Reloading it loses your unsaved changes." : ""));
    if (dialogButton("Reload")) {
        ImGui::CloseCurrentPopup();
        next_ = [this] {
            if (!notices_.check(session_->document().reload())) {
                session_->document().keepOpenVersion();
            }
        };
    }
    if (dialogButton("Keep mine") || escape()) {
        ImGui::CloseCurrentPopup();
        session_->document().keepOpenVersion();
    }
    ImGui::EndPopup();
}

void Editor::openSceneDialog() {
    if (!beginDialog(openSceneTitle)) {
        return;
    }
    labrador::AssetManager& assets = session_->engine().assets();
    if (ImGui::IsWindowAppearing()) {
        // Another program may have added scenes.
        notices_.check(assets.openIndex(labrador::IndexSource::Scan));
        search_.clear();
        ImGui::SetKeyboardFocusHere();
    }
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 28.0f);
    ImGui::InputTextWithHint("##search", "Search", &search_);
    ImGui::BeginChild("Scenes", {ImGui::GetFontSize() * 28.0f, ImGui::GetFontSize() * 16.0f},
                      ImGuiChildFlags_Borders);
    for (const labrador::AssetEntry* entry : assets.entriesOfType("Scene")) {
        if (matchesSearch(entry->path, search_) &&
            ImGui::Selectable(entry->path.c_str(), entry->path == session_->document().path(),
                              ImGuiSelectableFlags_NoAutoClosePopups)) {
            whenSaved([this, path = entry->path] { openScene(path); });
            openedScene_ = true;
        }
    }
    ImGui::EndChild();
    if (dialogButton("Cancel") || escape() || std::exchange(openedScene_, false)) {
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

void Editor::findAssetDialog() {
    if (!beginDialog(findAssetTitle)) {
        return;
    }
    if (ImGui::IsWindowAppearing()) {
        search_.clear();
        found_ = 0;
        ImGui::SetKeyboardFocusHere();
    }
    const float width = ImGui::GetFontSize() * 28.0f;
    ImGui::SetNextItemWidth(width);
    if (ImGui::InputTextWithHint("##search", "Name of a file", &search_)) {
        found_ = 0;
    }
    std::vector<const std::string*> matches;
    for (const auto& [path, entry] : session_->engine().assets().index().entries()) {
        if (matchesSearch(path, search_)) {
            matches.push_back(&path);
        }
    }
    const int count = static_cast<int>(matches.size());
    const int before = found_;
    found_ += (ImGui::IsKeyPressed(ImGuiKey_DownArrow) ? 1 : 0) - (ImGui::IsKeyPressed(ImGuiKey_UpArrow) ? 1 : 0);
    found_ = std::clamp(found_, 0, std::max(count - 1, 0));
    const std::string* chosen =
        ImGui::IsKeyPressed(ImGuiKey_Enter, false) && count > 0 ? matches[static_cast<std::size_t>(found_)] : nullptr;
    ImGui::BeginChild("Files", {width, ImGui::GetFontSize() * 16.0f}, ImGuiChildFlags_Borders);
    ImGuiListClipper clipper;
    clipper.Begin(count);
    if (count > 0) {
        clipper.IncludeItemByIndex(found_);
    }
    while (clipper.Step()) {
        for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
            const std::string& path = *matches[static_cast<std::size_t>(i)];
            if (ImGui::Selectable(path.c_str(), i == found_, ImGuiSelectableFlags_NoAutoClosePopups)) {
                chosen = &path;
            }
            if (i == found_ && found_ != before) {
                ImGui::SetScrollHereY();
            }
        }
    }
    ImGui::EndChild();
    if (chosen) {
        session_->revealing = *chosen;
        ImGui::SetWindowFocus("Assets");
    }
    if (dialogButton("Cancel") || escape() || chosen) {
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

void Editor::saveSceneDialog() {
    if (!beginDialog(saveSceneTitle)) {
        return;
    }
    ImGui::TextUnformatted("File in the project folder");
    if (ImGui::IsWindowAppearing()) {
        ImGui::SetKeyboardFocusHere();
    }
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 28.0f);
    const bool entered = ImGui::InputText("##path", &scenePath_, ImGuiInputTextFlags_EnterReturnsTrue);
    std::string path = scenePath_;
    std::ranges::replace(path, '\\', '/');
    if (!path.empty() && !path.ends_with(".scene")) {
        path += ".scene";
    }
    const std::string file = joinPath(session_->engine().project().folder, path);
    const bool exists = !path.empty() && platform_.files().isFile(file);
    const std::string resource = "res://" + path;
    if (exists && resource != session_->document().path()) {
        ImGui::TextColored(Colors::warning, "This file exists and will be replaced.");
    }
    if (!problem_.empty()) {
        ImGui::TextColored(Colors::error, "%s", problem_.c_str());
    }
    ImGui::Separator();
    if (dialogButton("Save", !path.empty()) || (entered && !path.empty())) {
        const auto slash = file.find_last_of('/');
        auto saved = platform_.files().createFolder(file.substr(0, slash));
        if (saved) {
            saved = session_->document().saveAs(resource);
        }
        if (saved) {
            // A new scene must be known to everything that lists or loads assets.
            notices_.check(session_->engine().assets().openIndex(labrador::IndexSource::Scan));
            next_ = std::exchange(afterNaming_, {});
            ImGui::CloseCurrentPopup();
        } else {
            problem_ = saved.error().text();
        }
    }
    if (dialogButton("Cancel") || escape()) {
        ImGui::CloseCurrentPopup();
        afterNaming_ = {};
    }
    ImGui::EndPopup();
}

}  // namespace mutt::shepherd::ui
