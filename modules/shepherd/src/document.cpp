#include "mutt/shepherd/document.h"

#include <algorithm>

#include "mutt/basenji/assert.h"
#include "mutt/beagle/log.h"
#include "mutt/boxer/physics_service.h"
#include "mutt/corgi/prefab_edit.h"
#include "mutt/dalmatian/camera.h"
#include "mutt/dalmatian/rendering_service.h"
#include "mutt/husky/script_service.h"
#include "mutt/shepherd/recovery.h"

namespace mutt::shepherd {

Document::Document(Engine& engine, HistoryLimits limits)
    : SceneObjects(engine.createWorld(corgi::WorldMode::Edit)), engine_(engine), history_(limits) {
    history_.clear();
    pages_.emplace_back();
}

void Document::replaced(std::string path) {
    show(0);
    pages_.resize(1);
    pages_.front().path = std::move(path);
    history_.clear();
    ++revision_;
}

void Document::show(std::size_t index) {
    if (index != shown_) {
        pages_[shown_].world = exchange(std::move(pages_[index].world));
        shown_ = index;
        ++revision_;
    }
}

void Document::create() {
    MUTT_ASSERT_MSG(!editing_, "a command is still open");
    show(0);
    const auto result = world().loadSceneText(R"({"format": "mutt.scene", "version": 2, "objects": []})", "");
    MUTT_ASSERT_MSG(result.ok(), "an empty scene could not be loaded");
    scene().createObject("Camera")->addComponent<dalmatian::Camera>();
    replaced("");
    remember(pages_.front(), "");
}

Result<void> Document::open(const std::string& path) {
    MUTT_ASSERT_MSG(!editing_, "a command is still open");
    // Read directly, because the asset manager could still have an older version.
    MUTT_TRY_ASSIGN(std::string text, engine_.assets().readText(path));
    MUTT_TRY(worldOf(pages_.front()).loadSceneText(text, path));
    if (const auto version = collie::versionOf(text); version && *version < corgi::sceneVersion) {
        MUTT_LOG_INFO("shepherd",
                      "{} was saved by an older version of the engine. It was converted, and the file changes when you save it",
                      path);
    }
    replaced(path);
    remember(pages_.front(), std::move(text));
    return {};
}

Result<void> Document::reload() {
    const std::string path = pages_[shown_].path;
    return isPrefab() ? discardPrefab() : open(path);
}

Result<std::string> Document::text() const {
    return isPrefab() ? corgi::writePrefab(scene()) : corgi::writeScene(scene());
}

// --- Prefabs ---

Result<void> Document::loadPrefab(Page& page, corgi::World& target) {
    MUTT_TRY_ASSIGN(std::string text, engine_.assets().readText(page.path));
    MUTT_TRY(target.loadPrefabText(text, page.path));
    remember(page, std::move(text));
    ++revision_;
    return {};
}

Result<void> Document::openPrefab(const std::string& path) {
    MUTT_ASSERT_MSG(!editing_, "a command is still open");
    if (const auto open = std::ranges::find(pages_, path, &Page::path); open != pages_.end()) {
        return showPage(open->id);
    }
    Page page{.id = lastPage_ + 1, .path = path, .world = engine_.createWorld(corgi::WorldMode::Edit)};
    MUTT_TRY(filePath(path));
    MUTT_TRY(loadPrefab(page, *page.world));
    ++lastPage_;
    pages_.push_back(std::move(page));
    show(pages_.size() - 1);
    return {};
}

Result<void> Document::closePrefab() {
    MUTT_ASSERT_MSG(!editing_, "a command is still open");
    show(0);
    return {};
}

Result<void> Document::discardPrefab() {
    MUTT_ASSERT_MSG(!editing_ && isPrefab(), "no prefab is open");
    MUTT_TRY(loadPrefab(pages_[shown_], world()));
    history_.forget(page());
    return {};
}

Result<void> Document::showPage(int id) {
    const auto found = std::ranges::find(pages_, id, &Page::id);
    MUTT_ASSERT_MSG(found != pages_.end(), "a command belongs to a file that is not open");
    if (id != 0 && id != page() && !history_.isChanged(id) && !isUpToDate(*found)) {
        // Nothing is lost, but the commands do not fit any more.
        MUTT_TRY(loadPrefab(*found, worldOf(*found)));
        history_.forget(id);
    }
    show(static_cast<std::size_t>(found - pages_.begin()));
    return {};
}

std::vector<std::string> Document::unsavedPaths() const {
    std::vector<std::string> result;
    for (const Page& page : pages_) {
        if (history_.isChanged(page.id)) {
            result.push_back(page.path);
        }
    }
    return result;
}

std::optional<std::string> Document::openText(const std::string& path) const {
    const auto page = std::ranges::find(pages_, path, &Page::path);
    if (page == pages_.end()) {
        return std::nullopt;
    }
    const corgi::Scene& content = worldOf(*page).scene();
    auto text = page->id == 0 ? corgi::writeScene(content) : corgi::writePrefab(content);
    return text ? std::optional(std::move(text).value()) : std::nullopt;
}

void Document::updateInstances() {
    corgi::Scene& scene = worldOf(pages_.front()).scene();
    if (!corgi::hasOutdatedInstances(scene)) {
        return;
    }
    const auto update = [&]() -> Result<void> {
        MUTT_TRY_ASSIGN(const std::vector<corgi::ObjectChange> changes, corgi::changesToUpdate(scene));
        MUTT_TRY(corgi::applyChanges(scene, changes));
        corgi::clearDeadReferences(scene);
        return {};
    };
    if (const auto result = update(); !result) {
        MUTT_LOG_ERROR("shepherd", "the instances of a prefab could not be updated: {}", result.error().text());
    }
    ++revision_;
}

// --- Files ---

void Document::remember(Page& page, std::string text) {
    page.fileText = std::move(text);
    // The first check reads the file. Another program could change it so soon that its time stays the same.
    page.fileStamp.reset();
}

bool Document::isChangedOnDisk() { return !isUpToDate(pages_[shown_]); }

bool Document::isUpToDate(Page& page) {
    const auto file = filePath(page.path);
    const auto stamp = file ? engine_.assets().files().stamp(*file) : std::nullopt;
    // A file that is gone is not a new version. The open scene can still be saved.
    if (!stamp || stamp == page.fileStamp) {
        return true;
    }
    const auto text = engine_.assets().files().readText(*file);
    if (!text || *text != page.fileText) {
        return !text.ok();
    }
    page.fileStamp = stamp;
    return true;
}

void Document::keepOpenVersion() {
    rememberFile(pages_[shown_]);
    history_.markUnsaved(page());
}

void Document::rememberFile(Page& page) {
    if (const auto file = filePath(page.path)) {
        if (auto text = engine_.assets().files().readText(*file)) {
            remember(page, std::move(text).value());
        }
    }
}

Result<void> Document::recover(const RecoveryCopy& copy) {
    MUTT_ASSERT_MSG(!editing_, "a command is still open");
    const auto isPrefabPath = [](const std::string& path) { return path.ends_with(".prefab"); };
    Result<void> result;
    const auto failed = [&](const std::string& path, const Error& error) {
        result = Error(error.code(), (path.empty() ? "the new scene" : path) + " could not be recovered: " + error.text());
    };
    const auto scene = std::ranges::find_if(copy.files, [&](const auto& file) { return !isPrefabPath(file.path); });
    if (scene == copy.files.end()) {
        if (const auto opened = copy.scene.empty() ? Result<void>() : open(copy.scene); !opened) {
            failed(copy.scene, opened.error());
        }
    } else if (const auto loaded = worldOf(pages_.front()).loadSceneText(scene->text, scene->path); loaded) {
        replaced(scene->path);
        rememberFile(pages_.front());
        history_.markUnsaved(0);
    } else {
        failed(scene->path, loaded.error());
    }
    for (const RecoveryCopy::File& file : copy.files) {
        if (!isPrefabPath(file.path)) {
            continue;
        }
        Page page{.id = lastPage_ + 1, .path = file.path, .world = engine_.createWorld(corgi::WorldMode::Edit)};
        if (const auto loaded = page.world->loadPrefabText(file.text, file.path); !loaded) {
            failed(file.path, loaded.error());
            continue;
        }
        rememberFile(page);
        ++lastPage_;
        history_.markUnsaved(page.id);
        pages_.push_back(std::move(page));
    }
    return result;
}

Result<std::string> Document::filePath(const std::string& path) const {
    constexpr std::string_view root = "res://";
    const bool isKnown = path.ends_with(".scene") || path.ends_with(".prefab");
    if (!path.starts_with(root) || !isKnown || path.find("..") != std::string::npos ||
        path.find('\\') != std::string::npos) {
        return Error(ErrorCode::InvalidArgument,
                     "\"" + path + "\" is not the path of a scene, such as res://scenes/main.scene");
    }
    return newfoundland::joinPath(engine_.assets().folders().project, std::string_view(path).substr(root.size()));
}

Result<void> Document::save() {
    return saveAs(std::string(path()));
}

Result<void> Document::saveAs(const std::string& path) {
    MUTT_ASSERT_MSG(!editing_, "a command is still open");
    if (path.ends_with(".prefab") != isPrefab() || (isPrefab() && path != this->path())) {
        return Error(ErrorCode::InvalidArgument, "a prefab cannot be saved under another name");
    }
    MUTT_TRY_ASSIGN(const std::string file, filePath(path));
    renameLayers();
    MUTT_TRY_ASSIGN(std::string content, text());
    const auto& files = engine_.assets().files();
    MUTT_TRY(files.createFolder(file.substr(0, file.rfind('/'))));
    MUTT_TRY(files.writeAtomic(file, std::string_view(content)));
    Page& current = pages_[shown_];
    current.path = path;
    remember(current, std::move(content));
    history_.markSaved(current.id);
    if (isPrefab()) {
        const labrador::FileChanges changes = engine_.assets().refresh();
        if (listener_) {
            listener_(changes);
        }
        updateInstances();
    }
    return {};
}

void Document::reloadScripts(std::span<const std::string> paths) {
    MUTT_ASSERT_MSG(!editing_, "a command is still open");
    for (const Page& page : pages_) {
        worldOf(page).service<husky::ScriptService>()->reload(paths);
    }
    ++revision_;
}

void Document::renameLayers() {
    const auto rendering =
        dalmatian::readRenderingSettings(engine_.registry(), engine_.project().section("rendering"));
    const auto physics = boxer::readPhysicsSettings(engine_.registry(), engine_.project().section("physics"));
    if (!rendering || !physics || (rendering->aliases.empty() && physics->aliases.empty())) {
        return;
    }
    const auto rename = [&](corgi::Component& component) {
        if (!component.type()) {
            return;
        }
        for (const collie::Property& property : component.type()->properties) {
            const bool collision = property.choices == "collisionLayers";
            if (!collision && property.choices != "renderLayers") {
                continue;
            }
            const collie::Var value = property.get(collie::TypeInfo::pointer(component));
            const auto* name = value.get<std::string>();
            const collie::Aliases& aliases = collision ? physics->aliases : rendering->aliases;
            if (name && aliases.contains(*name)) {
                const auto result =
                    property.set(collie::TypeInfo::pointer(component), collie::currentName(aliases, *name));
                MUTT_ASSERT_MSG(result.ok(), "a layer could not be renamed");
            }
        }
    };
    for (const auto& root : scene().roots()) {
        forEachInTree(*root, [&](const corgi::GameObject& object) {
            for (corgi::Component* component : object.allComponents()) {
                rename(*component);
            }
        });
    }
}

namespace {

// Puts the files back if a later step fails.
class FileSteps {
public:
    FileSteps(const newfoundland::FileSystem& files, const std::string& project) : files_(files), project_(project) {}

    std::string full(const std::string& path) const { return newfoundland::joinPath(project_, path); }

    Result<void> move(const std::string& from, const std::string& to) {
        MUTT_TRY(moveOne(from, to));
        if (files_.isFile(full(from + ".meta"))) {
            MUTT_TRY(moveOne(from + ".meta", to + ".meta"));
        }
        return {};
    }

    Result<void> write(const std::string& path, const std::string& before, const std::string& after) {
        MUTT_TRY_ASSIGN(const std::string now, files_.readText(full(path)));
        if (now != before) {
            return Error(ErrorCode::NotFound, "another program has changed " + path);
        }
        MUTT_TRY(files_.writeAtomic(full(path), std::string_view(after)));
        back_.push_back([this, path, before] { return files_.writeAtomic(full(path), std::string_view(before)); });
        return {};
    }

    void undo() {
        for (; !back_.empty(); back_.pop_back()) {
            if (const auto result = back_.back()(); !result) {
                MUTT_LOG_ERROR("shepherd", "a file could not be put back: {}", result.error().text());
            }
        }
    }

private:
    Result<void> moveOne(const std::string& from, const std::string& to) {
        const std::string target = full(to);
        MUTT_TRY(files_.createFolder(target.substr(0, target.rfind('/'))));
        MUTT_TRY(files_.move(full(from), target));
        back_.push_back([this, from, to] { return files_.move(full(to), full(from)); });
        return {};
    }

    const newfoundland::FileSystem& files_;
    const std::string& project_;
    std::vector<std::function<Result<void>()>> back_;
};

}  // namespace

Result<void> Document::applyFiles(const Command& command, bool forward) {
    const std::string& project = engine_.project().folder;
    FileSteps steps(engine_.assets().files(), project);
    std::vector<FileMove> moves = command.moves;
    std::vector<TextPatch> texts = command.texts;
    if (!forward) {
        std::ranges::reverse(moves);
        std::ranges::reverse(texts);
        for (FileMove& move : moves) {
            std::swap(move.from, move.to);
        }
        for (TextPatch& text : texts) {
            std::swap(text.before, text.after);
        }
    }
    constexpr std::string_view root = "res://";
    const auto moved = [&](const std::string& path) {
        for (const FileMove& move : moves) {
            const std::string from = std::string(root) + move.from;
            if (path == from || path.starts_with(from + "/")) {
                return std::string(root) + move.to + path.substr(from.size());
            }
        }
        return path;
    };
    // The open files whose text changes. A text is written where its file is after the moves forward.
    std::vector<std::pair<int, const TextPatch*>> changedPages;
    for (const TextPatch& text : texts) {
        for (const Page& page : pages_) {
            if ((forward ? moved(page.path) : page.path) != std::string(root) + text.path) {
                continue;
            }
            if (history_.isChanged(page.id)) {
                return Error(ErrorCode::Unavailable, page.path + " has unsaved changes. Save or discard them first");
            }
            changedPages.emplace_back(page.id, &text);
        }
    }
    bool newSettings = false;
    const auto run = [&]() -> Result<void> {
        const auto moveAll = [&]() -> Result<void> {
            for (const FileMove& move : moves) {
                MUTT_TRY(steps.move(move.from, move.to));
            }
            return {};
        };
        if (forward) {
            MUTT_TRY(moveAll());
        }
        for (const TextPatch& text : texts) {
            if (text.path == "project.mutt") {
                MUTT_TRY_ASSIGN(Project settings, parseProject(text.after));
                settings.folder = project;
                MUTT_TRY(steps.write(text.path, text.before, text.after));
                MUTT_TRY(engine_.setProject(std::move(settings)));
                newSettings = true;
            } else {
                MUTT_TRY(steps.write(text.path, text.before, text.after));
            }
        }
        return forward ? Result<void>() : moveAll();
    };
    if (auto result = run(); !result) {
        steps.undo();
        if (newSettings) {
            if (auto before = loadProject(engine_.assets().files(), std::string(project))) {
                const auto restored = engine_.setProject(std::move(before).value());
                MUTT_ASSERT_MSG(restored.ok(), "the project settings could not be restored");
            }
        }
        return result;
    }

    for (Page& page : pages_) {
        page.path = moved(page.path);
    }
    ++revision_;
    if (newSettings) {
        if (const auto settings =
                dalmatian::readRenderingSettings(engine_.registry(), engine_.project().section("rendering"),
                                                 &engine_.assets())) {
            for (const Page& page : pages_) {
                worldOf(page).service<dalmatian::RenderingService>()->setSettings(*settings);
            }
        }
    }
    const labrador::FileChanges changes = engine_.assets().refresh();
    // The objects keep their IDs, so the steps of the history still fit.
    for (const auto& [id, text] : changedPages) {
        Page& page = *std::ranges::find(pages_, id, &Page::id);
        const auto load = [&]() -> Result<void> {
            if (id != 0) {
                return loadPrefab(page, worldOf(page));
            }
            MUTT_TRY(worldOf(page).loadSceneText(text->after, page.path));
            remember(page, text->after);
            return {};
        };
        if (const auto loaded = load(); !loaded) {
            MUTT_LOG_ERROR("shepherd", "{}", loaded.error().text());
        }
    }
    if (listener_) {
        listener_(changes);
    }
    return {};
}

Result<void> Document::changeFiles(Command command) {
    MUTT_ASSERT_MSG(!command.changesScene(), "changes of objects need a CommandScope");
    if (editing_) {
        return Error(ErrorCode::Unavailable, "a change is still being made");
    }
    if (!command.changesFiles()) {
        return {};
    }
    MUTT_TRY(applyFiles(command, true));
    updateInstances();
    history_.add(std::move(command));
    return {};
}

Result<void> Document::apply(const Command& command, bool forward) {
    if (command.changesFiles()) {
        MUTT_TRY(applyFiles(command, forward));
    }
    const auto applyScene = [&]() -> Result<void> {
        if (forward) {
            MUTT_TRY(applyTiles(command.tiles, true));
        }
        MUTT_TRY(applyObjects(command.objects, forward));
        return forward ? Result<void>() : applyTiles(command.tiles, false);
    };
    auto result = applyScene();
    if (!result && command.changesFiles()) {
        if (const auto back = applyFiles(command, !forward); !back) {
            MUTT_LOG_ERROR("shepherd", "{}", back.error().text());
        }
    }
    updateInstances();
    ++revision_;
    return result;
}

namespace {

using collie::Array;
using collie::Object;
using collie::Value;

const Value* idOf(const Value& item) { return item.asObject() ? item.asObject()->find("id") : nullptr; }

// The same change for data that is not what it was when the change was made.
Object merge(const Object& current, const Object& from, const Object& to);

Array mergeComponents(const Array& current, const Array& from, const Array& to) {
    const auto in = [](const Array& list, const Value& item) -> const Value* {
        const auto found = std::ranges::find_if(list, [&](const Value& other) {
            return idOf(other) && idOf(item) && *idOf(other) == *idOf(item);
        });
        return found != list.end() ? &*found : nullptr;
    };
    Array result;
    for (const Value& item : current) {
        const Value* before = in(from, item);
        const Value* after = in(to, item);
        if (before && after) {
            result.emplace_back(merge(*item.asObject(), *before->asObject(), *after->asObject()));
        } else if (!before) {
            result.push_back(item);
        }
    }
    for (const Value& item : to) {
        if (!in(from, item) && !in(result, item)) {
            result.push_back(item);
        }
    }
    return result;
}

Object merge(const Object& current, const Object& from, const Object& to) {
    Object result = current;
    std::vector<std::string> names;
    for (const Object* side : {&from, &to}) {
        for (const auto& entry : *side) {
            if (std::ranges::find(names, entry.first) == names.end()) {
                names.push_back(entry.first);
            }
        }
    }
    static const Object nothing;
    for (const std::string& name : names) {
        const Value* before = from.find(name);
        const Value* after = to.find(name);
        if (before && after && *before == *after) {
            continue;
        }
        const Value* now = result.find(name);
        const auto objectOr = [](const Value* value) -> const Object& {
            return value && value->asObject() ? *value->asObject() : nothing;
        };
        if (name == "components" && now && now->asArray() && before && before->asArray() && after && after->asArray()) {
            result.set(name, mergeComponents(*now->asArray(), *before->asArray(), *after->asArray()));
        } else if (name == "transform" || name == "properties") {
            result.set(name, merge(objectOr(now), objectOr(before), objectOr(after)));
        } else if (after) {
            result.set(name, *after);
        } else {
            result.erase(name);
        }
    }
    return result;
}

}  // namespace

Result<void> Document::applyObjects(std::span<const ObjectPatch> patches, bool forward) {
    std::vector<corgi::ObjectChange> changes;
    changes.reserve(patches.size());
    for (const ObjectPatch& patch : patches) {
        const auto& from = forward ? patch.before : patch.after;
        const auto& to = forward ? patch.after : patch.before;
        const corgi::GameObject* object = find(patch.id);
        if (!from || !to) {
            changes.push_back({patch.id, to});
            continue;
        }
        if (!object) {
            continue;  // it came from a prefab, which does not have it any more
        }
        MUTT_TRY_ASSIGN(collie::Object now, corgi::writeObject(*object));
        corgi::ObjectState state = *to;
        if (now != from->data) {
            // A prefab was saved since.
            state.data = merge(now, from->data, to->data);
        }
        changes.push_back({patch.id, std::move(state)});
    }
    return changes.empty() ? Result<void>() : corgi::applyChanges(scene(), changes);
}

Result<void> Document::applyTiles(std::span<const TilePatch> patches, bool forward) {
    for (const TilePatch& patch : patches) {
        dachshund::Tilemap* tilemap = findTilemap(*this, patch.object, patch.component);
        if (!tilemap) {
            return Error(ErrorCode::NotFound, "the tilemap of a command is gone");
        }
        tilemap->restoreTiles(forward ? patch.after : patch.before);
    }
    return {};
}

namespace {

// Because other programs have moved, deleted, or changed the files.
bool cannotBeRetried(const Error& error) {
    return error.code() == ErrorCode::NotFound || error.code() == ErrorCode::AlreadyExists;
}

}  // namespace

Result<void> Document::showFor(const Command* command) {
    if (!command || !command->changesScene() || command->page == page()) {
        return {};
    }
    const std::size_t count = history_.commandCount();
    MUTT_TRY(showPage(command->page));
    if (history_.commandCount() != count) {
        return Error(ErrorCode::Unavailable,
                     path() + " was changed by another program, so its older changes cannot be undone any more");
    }
    return {};
}

Result<void> Document::undo() {
    if (editing_) {
        return Error(ErrorCode::Unavailable, "a change is still being made");
    }
    MUTT_TRY(showFor(history_.nextUndo()));
    if (const Command* command = history_.nextUndo()) {
        if (auto result = apply(*command, false); !result) {
            Error error = std::move(result).error().withContext("could not undo " + command->name);
            if (cannotBeRetried(error)) {
                history_.dropUndo();
            }
            return error;
        }
        history_.stepBack();
    }
    return {};
}

Result<void> Document::redo() {
    if (editing_) {
        return Error(ErrorCode::Unavailable, "a change is still being made");
    }
    MUTT_TRY(showFor(history_.nextRedo()));
    if (const Command* command = history_.nextRedo()) {
        if (auto result = apply(*command, true); !result) {
            Error error = std::move(result).error().withContext("could not redo " + command->name);
            if (cannotBeRetried(error)) {
                history_.dropRedo();
            }
            return error;
        }
        history_.stepForward();
    }
    return {};
}

}  // namespace mutt::shepherd
