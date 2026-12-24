#include "session.h"

#include <algorithm>
#include <chrono>
#include <utility>

#include "imgui_internal.h"
#include "mutt/beagle/log.h"
#include "mutt/engine/engine.h"
#include "mutt/engine/window_settings.h"
#include "mutt/husky/script_service.h"
#include "mutt/shepherd/asset_commands.h"
#include "mutt/shepherd/object_commands.h"

namespace mutt::shepherd::ui {

namespace {

std::string currentText(const Document& document) {
    auto text = document.text();
    return text ? std::move(text).value() : std::string();
}

}  // namespace

void Notices::warn(std::string text) {
    MUTT_LOG_WARN("shepherd", "{}", text);
    // The same problem once is enough.
    std::erase_if(list_, [&](const Notice& notice) { return notice.text == text; });
    list_.push_back({std::move(text), true});
}

bool Notices::check(const Result<void>& result) {
    if (!result) {
        warn(result.error().text());
    }
    return result.ok();
}

void Notices::draw() {
    constexpr double seconds = 5.0;
    const double now = ImGui::GetTime();
    std::erase_if(list_, [&](const Notice& notice) {
        return !notice.problem && notice.shownAt >= 0.0 && now - notice.shownAt > seconds;
    });
    const ImGuiViewport& viewport = *ImGui::GetMainViewport();
    const float gap = ImGui::GetFontSize() * 0.6f;
    const float width = ImGui::GetFontSize() * 24.0f;
    float bottom = viewport.WorkPos.y + viewport.WorkSize.y - gap;
    std::optional<std::size_t> closed;
    for (std::size_t i = list_.size(); i-- > 0;) {
        Notice& notice = list_[i];
        notice.shownAt = notice.shownAt < 0.0 ? now : notice.shownAt;
        ImGui::SetNextWindowPos({viewport.WorkPos.x + viewport.WorkSize.x - gap, bottom}, ImGuiCond_Always, {1, 1});
        ImGui::SetNextWindowSizeConstraints({0, 0}, {width, viewport.WorkSize.y});
        ImGui::SetNextWindowBgAlpha(0.95f);
        const std::string name = "##notice" + std::to_string(i);
        ImGui::Begin(name.c_str(), nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoDocking |
                         ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
                         ImGuiWindowFlags_NoNav);
        ImGui::BringWindowToDisplayFront(ImGui::GetCurrentWindow());
        if (notice.problem) {
            warningIcon("Click to close");
            ImGui::SameLine();
        }
        ImGui::PushTextWrapPos(width - gap);
        ImGui::TextUnformatted(notice.text.c_str());
        ImGui::PopTextWrapPos();
        if (ImGui::IsWindowHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            closed = i;
        }
        bottom -= ImGui::GetWindowSize().y + gap * 0.5f;
        ImGui::End();
    }
    if (closed) {
        list_.erase(list_.begin() + static_cast<std::ptrdiff_t>(*closed));
    }
}

Result<std::unique_ptr<Session>> Session::open(newfoundland::Platform& platform, dalmatian::GpuDevice& gpu,
                                               const std::string& folder, const EditorHost& host, Notices& notices) {
    const newfoundland::FileSystem& files = platform.files();
    EngineOptions options;
    MUTT_TRY_ASSIGN(options.project, loadProject(files, folder));
    options.gpu = &gpu;
    // Playing must not touch the saves of a player.
    options.userFolder = newfoundland::joinPath(folder, ".mutt-cache/user");
    MUTT_TRY(files.createFolder(options.userFolder));
    // Also in release builds, because the editor changes assets.
    options.indexSource = labrador::IndexSource::Scan;
    if (host.modules) {
        options.modules = host.modules();
    }
    std::unique_ptr<Session> session(new Session(platform, notices));
    MUTT_TRY_ASSIGN(session->engine_, Engine::create(*session->gamePlatform_, std::move(options)));
    if (host.editorModules) {
        session->editorModules_ = host.editorModules();
        for (const auto& module : session->editorModules_) {
            module->registerControls(session->customControls_);
        }
    }
    session->document_ = std::make_unique<Document>(*session->engine_);
    session->document_->onFilesChanged(
        [raw = session.get()](const labrador::FileChanges& changes) {
            raw->reloadScripts(changes);
            raw->readWindowShape();
        });
    emptyTrash(files, folder, std::chrono::duration_cast<std::chrono::seconds>(
                                  std::chrono::system_clock::now().time_since_epoch()).count());
    for (const MissingAsset& missing : findMissing(*session->document_)) {
        MUTT_LOG_WARN("shepherd", "{} is missing, and is used by {}", missing.path, missing.user);
    }
    session->state = loadProjectState(files, folder);
    session->readWindowShape();

    const std::string& start = session->engine_->project().startScene;
    const std::string scene = session->state.scene.empty() ? start : session->state.scene;
    session->document_->create();
    if (!scene.empty()) {
        Result<void> opened = session->document_->open(scene);
        if (!opened && scene != start && !start.empty()) {
            opened = session->document_->open(start);  // the last scene may have been deleted
        }
        notices.check(opened);
    }
    return session;
}

void Session::readWindowShape() {
    if (const auto window = readWindowSettings(engine_->project())) {
        windowShape_ = {std::max(window->width, 1), std::max(window->height, 1)};
    }
}

Session::~Session() {
    cancelMouse();
    scope_.reset();
    play_.reset();
}

dachshund::Tilemap* Session::paintedMap() const {
    return painting.on && !play_ ? findTilemap(*document_, painting.layer.object, painting.layer.component) : nullptr;
}

void Session::cancelMouse() {
    if (drag) {
        drag->cancel();
        drag.reset();
    }
    painting.stroke.reset();
}

void Session::change(const std::string& name, const std::function<void(CommandScope&)>& make) {
    const ImGuiID control = ImGui::GetActiveID();
    if (drag || painting.stroke || draft_ || (scope_ && control != scopeControl_)) {
        return;
    }
    if (!scope_) {
        scope_ = play_ ? std::make_unique<CommandScope>(static_cast<SceneObjects&>(*play_), name)
                       : std::make_unique<CommandScope>(*document_, name);
        scopeControl_ = control;
    }
    make(*scope_);
}

void Session::endFrame() {
    if (scope_) {
        if (scopeControl_ != 0 && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
            scope_->cancel();
            scope_.reset();
            ImGui::ClearActiveID();
        } else if (scopeControl_ == 0 || ImGui::GetActiveID() != scopeControl_ || scope_->error()) {
            finishChange();
        }
    }
    if (draft_) {
        if (draft_->control != 0 && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
            draft_.reset();
            ImGui::ClearActiveID();
        } else if (draft_->control == 0 || ImGui::GetActiveID() != draft_->control) {
            finishChange();
        }
    }
    if (!selection.existing(objects()).empty()) {
        selectedAssets.clear();
    }
    std::erase_if(selectedAssets, [&](const std::string& path) {
        const labrador::ProjectListing& listing = engine_->assets().listing();
        const std::string inside = path.substr(std::string_view("res://").size());
        return !listing.files.contains(inside) && !listing.folders.contains(inside);
    });
    const auto actions = std::exchange(later_, {});
    for (const auto& action : actions) {
        if (!isBusy()) {
            action();
        }
    }
    followPage();
}

void Session::followPage() {
    if (document_->page() == page_) {
        return;
    }
    views_[page_] = {state.viewPosition, state.viewHeight};
    page_ = document_->page();
    selection.clear();
    renaming = {};
    painting.on = false;
    applyTimeLimit(document_->world());
    if (const auto known = views_.find(page_); known != views_.end()) {
        state.viewPosition = known->second.position;
        state.viewHeight = known->second.height;
    } else if (const auto roots = document_->scene().roots(); !roots.empty()) {
        selection.set({roots.front()->fileId()});
        frameSelection = true;
    }
}

// --- Prefabs ---

const std::vector<corgi::PrefabDifference>& Session::differences(Id64 id) {
    static const std::vector<corgi::PrefabDifference> none;
    const corgi::GameObject* instance = play_ ? nullptr : document_->find(id);
    if (!instance || !instance->prefab()) {
        return none;
    }
    const auto [known, isNew] = differences_.try_emplace(id);
    // During a change, the marks stay as they were.
    if (isNew || (known->second.revision != document_->revision() && !isBusy())) {
        std::erase_if(differences_, [&](const auto& entry) {
            return entry.first != id && entry.second.revision != document_->revision();
        });
        known->second.revision = document_->revision();
        auto found = corgi::findDifferences(*instance);
        if (!found) {
            MUTT_LOG_WARN("shepherd", "{}", found.error().text());
        }
        auto inside = corgi::findChangesInside(*instance);
        known->second.inside = inside ? std::move(inside).value() : std::vector<corgi::InsideChange>();
        known->second.list = found ? std::move(found).value() : std::vector<corgi::PrefabDifference>();
    }
    return known->second.list;
}

std::string Session::changedIn(Id64 instance, Id64 object, Id64 component, std::string_view property) {
    static_cast<void>(differences(instance));
    const auto known = differences_.find(instance);
    if (known != differences_.end()) {
        for (const corgi::InsideChange& change : known->second.inside) {
            if (change.object == object && change.component == component && change.property == property) {
                return change.prefab;
            }
        }
    }
    return {};
}

void Session::revert(Id64 instance, Differences chosen) {
    later([this, instance, chosen = std::move(chosen)] {
        notices_.check(revertToPrefab(*document_, instance, chosen));
    });
}

void Session::apply(Id64 instance, Differences chosen, std::size_t level) {
    later([this, instance, chosen = std::move(chosen), level] {
        const auto refused = applyToPrefab(*document_, instance, chosen, level);
        if (!refused) {
            notices_.warn(refused.error().text());
        } else if (!refused->empty()) {
            notices_.warn(describe(*refused) + (refused->size() == 1 ? " was" : " were") +
                          " not applied, because the prefab cannot refer to other objects of the scene.");
        }
    });
}

void Session::createPrefabs(const std::vector<Id64>& objects, const std::string& folder) {
    later([this, objects, folder] {
        for (const Id64 id : objects) {
            const auto created = createPrefab(*document_, id, folder);
            if (!created) {
                notices_.warn(created.error().text());
                return;
            }
            revealing = created->path;
            if (!created->cleared.empty()) {
                std::string names;
                for (const std::string& name : created->cleared) {
                    names += "\n" + name;
                }
                notices_.warn("A prefab cannot refer to other objects of the scene. Only this instance keeps these values:" + names);
            }
        }
    });
}

void Session::play(bool project) {
    stop();
    finishChange();
    if (isBusy() || !canPlay()) {
        return;
    }
    auto started = project ? PlaySession::playProject(*engine_) : PlaySession::playScene(*engine_, *document_);
    if (!started) {
        notices_.warn(std::move(started).error().withContext("the game could not start").text());
        return;
    }
    play_ = std::move(started).value();
    play_->setProfiler(&profiler);
    applyTimeLimit(play_->world());
    textBeforePlaying_ = currentText(*document_);
    renaming = {};
}

void Session::stop() {
    if (!play_) {
        return;
    }
    finishChange();
    profiler.finish();
    play_.reset();
#if MUTT_DEV
    if (currentText(*document_) != textBeforePlaying_) {
        MUTT_LOG_ERROR("shepherd", "the open scene changed while the game ran. This is a mistake in the editor");
    }
#endif
}

void Session::finishChange() {
    if (scope_) {
        notices_.check(scope_->commit());
        scope_.reset();
    }
    if (const auto draft = std::exchange(draft_, std::nullopt)) {
        notices_.check(draft->save(draft->data));
    }
}

void Session::reloadScripts(const labrador::FileChanges& changes) {
    std::vector<std::string> paths;
    for (const std::string& path : changes.loaded) {
        if (engine_->assets().typeOf(path) == "Script") {
            paths.push_back(path);
        }
    }
    if (paths.empty()) {
        return;
    }
    document_->reloadScripts(paths);
    if (play_) {
        play_->world().service<husky::ScriptService>()->reload(paths);
        // Values of properties that are gone move to another place in the file.
        textBeforePlaying_ = currentText(*document_);
    }
}

void Session::filesChanged(const labrador::FileChanges& changes) {
    for (const std::string& path : changes.loaded) {
        MUTT_LOG_INFO("shepherd", "{} has changed and was loaded again", path);
    }
    for (const std::string& path : changes.removed) {
        std::string users;
        for (const std::string& user : findUses(*document_, std::vector<std::string>{path})) {
            users += (users.empty() ? "" : ", ") + (user.empty() ? std::string("the open scene") : user);
        }
        if (!users.empty()) {
            MUTT_LOG_WARN("shepherd", "{} is gone, and is still used by {}", path, users);
        }
    }
    reloadScripts(changes);
    document_->updateInstances();
    if (play_) {
        textBeforePlaying_ = currentText(*document_);
    }
}

void Session::changeData(const std::string& key, collie::Object data,
                         std::function<Result<void>(collie::Object)> save) {
    const ImGuiID control = ImGui::GetActiveID();
    if (drag || painting.stroke || scope_ || (draft_ && (draft_->key != key || draft_->control != control))) {
        return;
    }
    draft_ = Draft{key, std::move(data), std::move(save), control};
}

const collie::Object* Session::changedData(const std::string& key) const {
    return draft_ && draft_->key == key ? &draft_->data : nullptr;
}

void Session::selectAssets(std::vector<std::string> paths) {
    selection.clear();
    selectedAssets = std::move(paths);
}

void Session::afterMove(const Result<std::vector<std::string>>& scripts) {
    if (!scripts) {
        notices_.warn(scripts.error().text());
        return;
    }
    if (!scripts->empty()) {
        std::string names;
        for (const std::string& path : *scripts) {
            names += "\n" + path;
        }
        notices_.warn("The code of these scripts still has the old path:" + names);
    }
}

void Session::applyTimeLimit(corgi::World& world) const {
    world.service<husky::ScriptService>()->setTimeLimit(
        std::chrono::milliseconds(static_cast<std::int64_t>(scriptTimeLimit_ * 1000.0f)));
}

void Session::setScriptTimeLimit(float seconds) {
    scriptTimeLimit_ = seconds;
    applyTimeLimit(document_->world());
    if (play_) {
        applyTimeLimit(play_->world());
    }
}

void Session::selectCreated(const Result<std::vector<Id64>>& created) {
    if (created) {
        selection.set(*created);
    } else {
        notices_.warn(created.error().text());
    }
}

void Session::createObject(const std::string& name, Id64 parent,
                           const std::vector<std::string_view>& components) {
    const auto* object = document_->find(parent);
    const Vec2 position = object ? object->transform().worldPosition() : state.viewPosition;
    const auto created = shepherd::createObject(*document_, name, parent, position, components);
    if (created) {
        selection.set({*created});
        renaming = *created;
    } else {
        notices_.warn(created.error().text());
    }
}

void Session::deleteSelection() {
    if (canEdit() && !selection.existing(*document_).empty()) {
        notices_.check(deleteObjects(*document_, selection.ids()));
    }
}

void Session::duplicateSelection() {
    if (canEdit() && !selection.existing(*document_).empty()) {
        selectCreated(duplicateObjects(*document_, selection.ids()));
    }
}

bool Session::copySelection() {
    if (!canEdit() || selection.existing(*document_).empty()) {
        return false;
    }
    const auto text = copyObjects(*document_, selection.ids());
    if (!text) {
        notices_.warn(text.error().text());
        return false;
    }
    return notices_.check(platform_.setClipboardText(*text));
}

void Session::cutSelection() {
    if (copySelection()) {
        deleteSelection();
    }
}

void Session::paste() {
    if (!canEdit()) {
        return;
    }
    // Other text on the clipboard is not a mistake.
    if (const std::string text = platform_.clipboardText(); isClipboardText(text)) {
        selectCreated(pasteObjects(*document_, text));
    }
}

void Session::dropSelection() {
    if (!canEdit() || selection.existing(*document_).empty()) {
        return;
    }
    const auto stay = dropToGround(*document_, selection.ids());
    if (!stay) {
        notices_.warn(stay.error().text());
    } else if (stay->size() == 1) {
        notices_.inform("There is no ground below \"" + stay->front() + "\".");
    } else if (!stay->empty()) {
        notices_.inform("There is no ground below " + std::to_string(stay->size()) + " objects.");
    }
}

void Session::selectAll() {
    std::vector<Id64> all;
    for (const auto& root : objects().scene().roots()) {
        forEachInTree(*root, [&](const corgi::GameObject& object) { all.push_back(object.fileId()); });
    }
    selection.set(std::move(all));
}

void Session::undo() {
    const Command* next = document_->history().nextUndo();
    if (canEdit() || (next && !next->changesScene() && !isBusy())) {
        notices_.check(document_->undo());
    }
}

void Session::redo() {
    const Command* next = document_->history().nextRedo();
    if (canEdit() || (next && !next->changesScene() && !isBusy())) {
        notices_.check(document_->redo());
    }
}

Result<void> Session::saveState() {
    state.scene = document_->scenePath();
    if (const auto scene = views_.find(0); page_ != 0 && scene != views_.end()) {
        state.viewPosition = scene->second.position;
        state.viewHeight = scene->second.height;
    }
    return saveProjectState(platform_.files(), engine_->project().folder, state);
}

}  // namespace mutt::shepherd::ui
