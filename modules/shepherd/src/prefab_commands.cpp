#include "mutt/shepherd/prefab_commands.h"

#include <algorithm>
#include <format>

#include "mutt/shepherd/asset_commands.h"

namespace mutt::shepherd {
namespace {

using corgi::GameObject;
using corgi::PrefabDifference;

Result<const GameObject*> findInstance(const Document& document, Id64 id) {
    const GameObject* object = document.find(id);
    if (!object || !object->prefab()) {
        return Error(ErrorCode::NotFound, "the object is not an instance of a prefab");
    }
    return object;
}

// A name that works for a file.
std::string fileNameFor(std::string name) {
    std::ranges::replace_if(name, [](char c) {
        return static_cast<unsigned char>(c) < 32 || std::string_view("/\\:*?\"<>|").find(c) != std::string_view::npos;
    }, '_');
    return checkFileName(name) ? name : "Prefab";
}

}  // namespace

std::string describe(std::span<const PrefabDifference> differences) {
    if (differences.size() != 1) {
        return std::format("{} changes", differences.size());
    }
    const PrefabDifference& only = differences.front();
    return only.kind == PrefabDifference::Kind::Property ? only.property : only.name;
}

Result<CreatedPrefab> createPrefab(Document& document, Id64 id, const std::string& folder) {
    const GameObject* object = document.find(id);
    if (!object) {
        return Error(ErrorCode::NotFound, "the object does not exist");
    }
    MUTT_TRY_ASSIGN(corgi::NewPrefab made, corgi::makePrefab(*object));
    const std::string name = fileNameFor(object->name());
    std::string path = pathIn(folder, name + ".prefab");
    MUTT_TRY_ASSIGN(Command file, [&]() -> Result<Command> {
        for (int number = 2;; ++number) {
            auto staged = stageFile(document, path, made.text);
            if (staged || staged.error().code() != ErrorCode::AlreadyExists) {
                return staged;
            }
            path = pathIn(folder, std::format("{} {}.prefab", name, number));
        }
    }());
    CommandScope edit(document, "Create " + nameOf(path));
    edit.changeFiles(std::move(file));
    edit.linkToPrefab(id, path);
    MUTT_TRY(edit.commit());
    return CreatedPrefab{std::move(path), std::move(made.cleared)};
}

const GameObject* instanceOf(const SceneObjects& scene, Id64 id) {
    const GameObject* object = scene.find(id);
    while (object && !object->prefab()) {
        object = object->parent();
    }
    return object;
}

std::string prefabPathOf(const GameObject& instance) {
    return instance.prefab() && instance.prefab()->asset.slot() ? instance.prefab()->asset.path() : std::string();
}

std::vector<std::string> prefabPathsOf(const GameObject& instance, const PrefabDifference& difference) {
    std::vector<std::string> paths;
    for (const auto& prefab : corgi::prefabsOf(instance, difference)) {
        paths.push_back(prefab.path());
    }
    return paths;
}

Result<void> revertToPrefab(Document& document, Id64 id, std::span<const PrefabDifference> differences) {
    MUTT_TRY_ASSIGN(const GameObject* instance, findInstance(document, id));
    MUTT_TRY_ASSIGN(const auto changes, corgi::changesToRevert(*instance, differences));
    CommandScope edit(document, "Revert " + describe(differences));
    edit.change(changes);
    return edit.commit();
}

Result<std::vector<PrefabDifference>> applyToPrefab(Document& document, Id64 id,
                                                    std::span<const PrefabDifference> differences,
                                                    std::size_t level) {
    MUTT_TRY_ASSIGN(const GameObject* instance, findInstance(document, id));
    MUTT_TRY_ASSIGN(corgi::AppliedDifferences applied, corgi::applyDifferences(*instance, differences, level));
    if (applied.applied.empty()) {
        return applied.refused.empty()
                   ? Result<std::vector<PrefabDifference>>(std::move(applied.refused))
                   : Error(ErrorCode::InvalidArgument,
                           std::format("{} refers to objects outside of the prefab, which its file cannot do",
                                       describe(std::span(applied.refused).first(1))));
    }
    const std::string path = level == 0 ? prefabPathOf(*instance) : prefabPathsOf(*instance, differences.front())[level];
    MUTT_TRY_ASSIGN(const std::string before, document.engine().assets().readText(path));
    CommandScope edit(document, std::format("Apply {} to {}", describe(applied.applied), nameOf(path)));
    Command file;
    file.texts.push_back({path.substr(std::string_view("res://").size()), before, applied.prefab});
    edit.changeFiles(std::move(file));
    if (!edit.error()) {
        // The new prefab is loaded, and the scene still has instances of the old one.
        MUTT_TRY_ASSIGN(const auto changes, corgi::changesToRevert(*instance, applied.applied));
        edit.change(changes);
    }
    MUTT_TRY(edit.commit());
    return std::move(applied.refused);
}

Result<void> unlinkPrefab(Document& document, Id64 id) {
    MUTT_TRY_ASSIGN(const GameObject* instance, findInstance(document, id));
    CommandScope edit(document, "Unlink " + instance->name());
    edit.unlinkFromPrefab(id);
    return edit.commit();
}

}  // namespace mutt::shepherd
