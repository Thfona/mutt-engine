#include "editor.h"

#include <algorithm>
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
constexpr const char* locked = "Project in use";
constexpr const char* changedOnDisk = "Scene changed on disk";
constexpr const char* openSceneTitle = "Open scene";
constexpr const char* saveSceneTitle = "Save scene as";

bool beginDialog(const char* name) {
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, {0.5f, 0.5f});
    return ImGui::BeginPopupModal(name, nullptr, ImGuiWindowFlags_AlwaysAutoResize);
}

void dialogText(const std::string& text) {
    ImGui::PushTextWrapPos(ImGui::GetFontSize() * 28.0f);
    ImGui::TextUnformatted(text.c_str());
    ImGui::PopTextWrapPos();
    ImGui::Spacing();
}

bool escape() { return ImGui::IsKeyPressed(ImGuiKey_Escape, false); }

}  // namespace

Editor::Editor(newfoundland::Platform& platform, newfoundland::WindowId window, dalmatian::GpuDevice& gpu,
               EditorOptions options)
    : platform_(platform),
      window_(window),
      gpu_(gpu),
      options_(std::move(options)),
      start_(platform, window),
      scene_(gpu) {
    recent_.load(platform_.files(), options_.userFolder);
    ImGui::GetIO().IniFilename = nullptr;
    if (const auto layout = platform_.files().readText(joinPath(options_.userFolder, layoutFile))) {
        ImGui::LoadIniSettingsFromMemory(layout->c_str(), layout->size());
    }
    if (!options_.project.empty()) {
        next_ = [this] { openProject(options_.project); };
    }
}

Editor::~Editor() {
    closeProject();
    saveLayout();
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
        session_->finishChange();
        session_->drag.reset();
        notices_.check(session_->saveState());
        session_.reset();
    }
    lock_.reset();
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
    hierarchy_ = {};
    inspector_ = {};
    recent_.add({session_->engine().project().name, folder});
    notices_.check(recent_.save(platform_.files(), options_.userFolder));
}

void Editor::newScene() {
    session_->finishChange();
    session_->selection.clear();
    session_->document().create();
}

void Editor::openScene(const std::string& path) {
    session_->finishChange();
    if (notices_.check(session_->document().open(path))) {
        session_->selection.clear();
    }
}

void Editor::whenSaved(Action action) {
    if (session_) {
        session_->finishChange();
    }
    if (!session_ || !session_->document().isChanged()) {
        next_ = std::move(action);
        return;
    }
    afterSaving_ = std::move(action);
    openDialog_ = unsaved;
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

// --- Frame ---

void Editor::handleEvents() {
    for (const auto& event : platform_.events()) {
        if (std::holds_alternative<newfoundland::QuitEvent>(event)) {
            whenSaved([this] { finished_ = true; });
        } else if (const auto* chosen = std::get_if<newfoundland::FolderChosenEvent>(&event)) {
            start_.folderChosen(*chosen);
        }
    }
    // Looking at the file is cheap, but there is no need to do it in every frame.
    constexpr std::uint64_t second = 1'000'000'000;
    const std::uint64_t now = platform_.ticksNs();
    if (session_ && !session_->isBusy() && !openDialog_ && !ImGui::IsPopupOpen(changedOnDisk) &&
        now - lastDiskCheck_ >= second) {
        lastDiskCheck_ = now;
        if (const auto scripts = session_->engine().assets().reloadChanged("Script"); !scripts.empty()) {
            session_->reloadScripts(scripts);
        }
        if (session_->document().isChangedOnDisk()) {
            openDialog_ = changedOnDisk;
        }
    }
}

void Editor::update() {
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
        menuBar();
        banner();
        const ImGuiID dockspace = ImGui::DockSpaceOverViewport(ImGui::GetID("Dockspace"));
        if (std::exchange(resetLayout_, false) || ImGui::DockBuilderGetNode(dockspace)->IsLeafNode()) {
            defaultLayout(dockspace);
        }
        hierarchy_.draw(*session_);
        inspector_.draw(*session_, options_.textures);
        scene_.draw(*session_, options_.textures);
        shortcuts();
        session_->endFrame();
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
    if (session_) {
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
    const ImGuiID left = ImGui::DockBuilderSplitNode(center, ImGuiDir_Left, 0.22f, nullptr, &center);
    ImGui::DockBuilderDockWindow("Hierarchy", left);
    ImGui::DockBuilderDockWindow("Scene", center);
    ImGui::DockBuilderDockWindow("Inspector", right);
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
    if (ImGui::BeginMenu("File")) {
        if (ImGui::MenuItem("New scene", "Ctrl+N")) {
            whenSaved([this] { newScene(); });
        }
        if (ImGui::MenuItem("Open scene...", "Ctrl+O")) {
            openDialog_ = openSceneTitle;
        }
        if (ImGui::MenuItem("Save scene", "Ctrl+S")) {
            save();
        }
        if (ImGui::MenuItem("Save scene as...")) {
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
        if (ImGui::MenuItem((undo + "###undo").c_str(), "Ctrl+Z", false, history.nextUndo() != nullptr)) {
            session.later([&session] { session.undo(); });
        }
        if (ImGui::MenuItem((redo + "###redo").c_str(), "Ctrl+Y", false, history.nextRedo() != nullptr)) {
            session.later([&session] { session.redo(); });
        }
        ImGui::Separator();
        const bool any = !session.selection.existing(session.document()).empty();
        if (ImGui::MenuItem("Cut", "Ctrl+X", false, any)) {
            session.later([&session] { session.cutSelection(); });
        }
        if (ImGui::MenuItem("Copy", "Ctrl+C", false, any)) {
            session.copySelection();
        }
        if (ImGui::MenuItem("Paste", "Ctrl+V")) {
            session.later([&session] { session.paste(); });
        }
        if (ImGui::MenuItem("Duplicate", "Ctrl+D", false, any)) {
            session.later([&session] { session.duplicateSelection(); });
        }
        if (ImGui::MenuItem("Delete", "Delete", false, any)) {
            session.later([&session] { session.deleteSelection(); });
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Select all", "Ctrl+A")) {
            session.selectAll();
        }
        if (ImGui::MenuItem("Show selection", "F", false, any)) {
            session.frameSelection = true;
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
    } else if (pressed(ImGuiKey_Delete)) {
        session.later([&session] { session.deleteSelection(); });
    } else if (pressed(ImGuiKey_F2)) {
        const std::vector<Id64> selected = session.selection.existing(session.document());
        session.renaming = selected.empty() ? Id64{} : selected.back();
    } else if (pressed(ImGuiKey_F)) {
        session.frameSelection = true;
    } else if (!session.drag) {
        const std::pair<ImGuiKey, TransformTool> tools[] = {{ImGuiKey_Q, TransformTool::Select},
                                                            {ImGuiKey_W, TransformTool::Move},
                                                            {ImGuiKey_E, TransformTool::Rotate},
                                                            {ImGuiKey_R, TransformTool::Scale}};
        for (const auto& [key, tool] : tools) {
            if (pressed(key)) {
                session.tool = tool;
            }
        }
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
        unsavedDialog();
        changedOnDiskDialog();
        openSceneDialog();
        saveSceneDialog();
    }
}

void Editor::unsavedDialog() {
    if (!beginDialog(unsaved)) {
        return;
    }
    dialogText("The scene has changes that are not saved.");
    if (dialogButton("Save")) {
        ImGui::CloseCurrentPopup();
        save(std::exchange(afterSaving_, {}));
    }
    if (dialogButton("Discard")) {
        ImGui::CloseCurrentPopup();
        next_ = std::exchange(afterSaving_, {});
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
