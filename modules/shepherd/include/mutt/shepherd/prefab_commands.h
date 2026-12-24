#pragma once

#include <span>
#include <string>
#include <vector>

#include "mutt/corgi/prefab_edit.h"
#include "mutt/shepherd/command.h"

// Making prefabs, and moving values between them and their instances. Each command is one undo step.
// See docs/specs/shepherd.md §9.1.

namespace mutt::shepherd {

struct CreatedPrefab {
    std::string path;
    // Properties that are empty in the prefab, because they refer to other objects of the scene. The instance keeps them.
    std::vector<std::string> cleared;
};
// Saves the object as a prefab with its name in this folder. The object becomes an instance of it.
Result<CreatedPrefab> createPrefab(Document& document, Id64 object, const std::string& folder);

// The instance that an object belongs to: the object itself or the nearest object above it. nullptr if there is none.
const corgi::GameObject* instanceOf(const SceneObjects& scene, Id64 object);
// The path of its prefab. Empty if there is none.
std::string prefabPathOf(const corgi::GameObject& instance);

// Uses what the prefab has again. All differences must be from findDifferences of this instance.
Result<void> revertToPrefab(Document& document, Id64 instance, std::span<const corgi::PrefabDifference> differences);
// Moves the differences into the prefab, which is saved at once and changes all other instances. Returns those that stay
// because they refer to objects outside of the prefab. Fails if none can be moved.
Result<std::vector<corgi::PrefabDifference>> applyToPrefab(Document& document, Id64 instance,
                                                           std::span<const corgi::PrefabDifference> differences,
                                                           std::size_t level = 0);
// The paths of the prefabs that a difference can be applied to, for `level`. The first is that of the instance, and each
// of the others is inside the one before it.
std::vector<std::string> prefabPathsOf(const corgi::GameObject& instance, const corgi::PrefabDifference& difference);
// Turns the instance into ordinary objects.
Result<void> unlinkPrefab(Document& document, Id64 instance);

// Such as "tint", "Hat", or "4 changes", for the names of commands and for lists.
std::string describe(std::span<const corgi::PrefabDifference> differences);

}  // namespace mutt::shepherd
