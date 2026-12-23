#include "mutt/shepherd/document.h"

#include "mutt/basenji/assert.h"
#include "mutt/dalmatian/camera.h"
#include "mutt/husky/script_service.h"

namespace mutt::shepherd {

using corgi::GameObject;

Document::Document(Engine& engine, HistoryLimits limits)
    : engine_(engine), world_(engine.createWorld(corgi::WorldMode::Edit)), history_(limits) {
    history_.clear();
}

void Document::replaced(std::string path) {
    path_ = std::move(path);
    byId_.clear();
    history_.clear();
}

void Document::create() {
    MUTT_ASSERT_MSG(!editing_, "a command is still open");
    const auto result = world_->loadSceneText(R"({"format": "mutt.scene", "version": 1, "objects": []})", "");
    MUTT_ASSERT_MSG(result.ok(), "an empty scene could not be loaded");
    scene().createObject("Camera")->addComponent<dalmatian::Camera>();
    replaced("");
    remember("");
}

Result<void> Document::open(const std::string& path) {
    MUTT_ASSERT_MSG(!editing_, "a command is still open");
    // Read directly, because the asset manager could still have an older version.
    MUTT_TRY_ASSIGN(std::string text, engine_.assets().readText(path));
    MUTT_TRY(world_->loadSceneText(text, path));
    replaced(path);
    remember(std::move(text));
    return {};
}

void Document::remember(std::string text) {
    fileText_ = std::move(text);
    fileStamp_.reset();
    if (const auto file = filePath(path_)) {
        fileStamp_ = engine_.assets().files().stamp(*file);
    }
}

bool Document::isChangedOnDisk() {
    const auto file = filePath(path_);
    const auto stamp = file ? engine_.assets().files().stamp(*file) : std::nullopt;
    // A file that is gone is not a new version. The open scene can still be saved.
    if (!stamp || stamp == fileStamp_) {
        return false;
    }
    const auto text = engine_.assets().files().readText(*file);
    if (!text || *text != fileText_) {
        return text.ok();
    }
    fileStamp_ = stamp;
    return false;
}

void Document::keepOpenVersion() {
    if (const auto file = filePath(path_)) {
        if (auto text = engine_.assets().files().readText(*file)) {
            remember(std::move(text).value());
        }
    }
    history_.markUnsaved();
}

Result<std::string> Document::filePath(const std::string& path) const {
    constexpr std::string_view root = "res://";
    if (!path.starts_with(root) || !path.ends_with(".scene") || path.find("..") != std::string::npos ||
        path.find('\\') != std::string::npos) {
        return Error(ErrorCode::InvalidArgument,
                     "\"" + path + "\" is not the path of a scene, such as res://scenes/main.scene");
    }
    return newfoundland::joinPath(engine_.assets().folders().project, std::string_view(path).substr(root.size()));
}

Result<void> Document::save() {
    return saveAs(path_);
}

Result<void> Document::saveAs(const std::string& path) {
    MUTT_ASSERT_MSG(!editing_, "a command is still open");
    MUTT_TRY_ASSIGN(const std::string file, filePath(path));
    MUTT_TRY_ASSIGN(std::string content, text());
    const auto& files = engine_.assets().files();
    MUTT_TRY(files.createFolder(file.substr(0, file.rfind('/'))));
    MUTT_TRY(files.writeAtomic(file, std::string_view(content)));
    path_ = path;
    remember(std::move(content));
    history_.markSaved();
    return {};
}

GameObject* Document::find(Id64 id) const {
    const auto lookUp = [&]() -> GameObject* {
        const auto it = byId_.find(id);
        GameObject* object = it != byId_.end() ? world_->find(it->second) : nullptr;
        return object && !object->isDestroyed() && object->fileId() == id ? object : nullptr;
    };
    if (GameObject* object = lookUp()) {
        return object;
    }
    byId_.clear();
    for (const auto& root : scene().roots()) {
        forEachInTree(*root, [&](GameObject& object) { byId_.emplace(object.fileId(), object.handle()); });
    }
    return lookUp();
}

void Document::reloadScripts(std::span<const std::string> paths) {
    MUTT_ASSERT_MSG(!editing_, "a command is still open");
    world_->service<husky::ScriptService>()->reload(paths);
}

Result<void> Document::apply(const Command& command, bool forward) {
    std::vector<corgi::ObjectChange> changes;
    changes.reserve(command.objects.size());
    for (const ObjectPatch& patch : command.objects) {
        changes.push_back({patch.id, forward ? patch.after : patch.before});
    }
    return corgi::applyChanges(scene(), changes);
}

Result<void> Document::undo() {
    if (editing_) {
        return Error(ErrorCode::Unavailable, "a change is still being made");
    }
    if (const Command* command = history_.nextUndo()) {
        if (auto result = apply(*command, false); !result) {
            return std::move(result).error().withContext("could not undo " + command->name);
        }
        history_.stepBack();
    }
    return {};
}

Result<void> Document::redo() {
    if (editing_) {
        return Error(ErrorCode::Unavailable, "a change is still being made");
    }
    if (const Command* command = history_.nextRedo()) {
        if (auto result = apply(*command, true); !result) {
            return std::move(result).error().withContext("could not redo " + command->name);
        }
        history_.stepForward();
    }
    return {};
}

}  // namespace mutt::shepherd
