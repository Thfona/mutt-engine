#include "mutt/shepherd/document.h"

#include <algorithm>

#include "mutt/basenji/assert.h"
#include "mutt/beagle/log.h"
#include "mutt/boxer/physics_service.h"
#include "mutt/dalmatian/camera.h"
#include "mutt/dalmatian/rendering_service.h"
#include "mutt/husky/script_service.h"

namespace mutt::shepherd {

Document::Document(Engine& engine, HistoryLimits limits)
    : SceneObjects(engine.createWorld(corgi::WorldMode::Edit)), engine_(engine), history_(limits) {
    history_.clear();
}

void Document::replaced(std::string path) {
    path_ = std::move(path);
    history_.clear();
}

void Document::create() {
    MUTT_ASSERT_MSG(!editing_, "a command is still open");
    const auto result = world().loadSceneText(R"({"format": "mutt.scene", "version": 2, "objects": []})", "");
    MUTT_ASSERT_MSG(result.ok(), "an empty scene could not be loaded");
    scene().createObject("Camera")->addComponent<dalmatian::Camera>();
    replaced("");
    remember("");
}

Result<void> Document::open(const std::string& path) {
    MUTT_ASSERT_MSG(!editing_, "a command is still open");
    // Read directly, because the asset manager could still have an older version.
    MUTT_TRY_ASSIGN(std::string text, engine_.assets().readText(path));
    MUTT_TRY(world().loadSceneText(text, path));
    if (const auto version = collie::versionOf(text); version && *version < corgi::sceneVersion) {
        MUTT_LOG_INFO("shepherd",
                      "{} was saved by an older version of the engine. It was converted, and the file changes when you save it",
                      path);
    }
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
    renameLayers();
    MUTT_TRY_ASSIGN(std::string content, text());
    const auto& files = engine_.assets().files();
    MUTT_TRY(files.createFolder(file.substr(0, file.rfind('/'))));
    MUTT_TRY(files.writeAtomic(file, std::string_view(content)));
    path_ = path;
    remember(std::move(content));
    history_.markSaved();
    return {};
}

void Document::reloadScripts(std::span<const std::string> paths) {
    MUTT_ASSERT_MSG(!editing_, "a command is still open");
    world().service<husky::ScriptService>()->reload(paths);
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

    constexpr std::string_view root = "res://";
    for (const FileMove& move : moves) {
        const std::string from = std::string(root) + move.from;
        if (path_ == from || path_.starts_with(from + "/")) {
            path_ = std::string(root) + move.to + path_.substr(from.size());
        }
    }
    for (const TextPatch& text : texts) {
        if (std::string(root) + text.path == path_) {
            remember(text.after);
        }
    }
    if (newSettings) {
        if (const auto settings =
                dalmatian::readRenderingSettings(engine_.registry(), engine_.project().section("rendering"),
                                                 &engine_.assets())) {
            world().service<dalmatian::RenderingService>()->setSettings(*settings);
        }
    }
    const labrador::FileChanges changes = engine_.assets().refresh();
    if (listener_) {
        listener_(changes);
    }
    return {};
}

Result<void> Document::changeFiles(Command command) {
    MUTT_ASSERT_MSG(!command.changesScene(), "a command changes files or the scene, but not both");
    if (editing_) {
        return Error(ErrorCode::Unavailable, "a change is still being made");
    }
    if (!command.changesFiles()) {
        return {};
    }
    MUTT_TRY(applyFiles(command, true));
    history_.add(std::move(command));
    return {};
}

Result<void> Document::apply(const Command& command, bool forward) {
    if (command.changesFiles()) {
        return applyFiles(command, forward);
    }
    if (forward) {
        MUTT_TRY(applyTiles(command.tiles, true));
    }
    std::vector<corgi::ObjectChange> changes;
    changes.reserve(command.objects.size());
    for (const ObjectPatch& patch : command.objects) {
        changes.push_back({patch.id, forward ? patch.after : patch.before});
    }
    if (!changes.empty()) {
        MUTT_TRY(corgi::applyChanges(scene(), changes));
    }
    return forward ? Result<void>() : applyTiles(command.tiles, false);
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

Result<void> Document::undo() {
    if (editing_) {
        return Error(ErrorCode::Unavailable, "a change is still being made");
    }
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
