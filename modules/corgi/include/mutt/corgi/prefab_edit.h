#pragma once

#include <cstddef>
#include <span>
#include <string>
#include <vector>

#include "mutt/corgi/prefab.h"
#include "mutt/corgi/scene_edit.h"

// Compares prefab instances with their prefab, and moves values between them, for the editor. In edit mode only.
// See docs/specs/shepherd.md §9.1.

namespace mutt::corgi {

// One thing that an instance has in another way than its prefab.
struct PrefabDifference {
    enum class Kind { Property, AddedComponent, AddedObject, RemovedComponent, RemovedObject };
    Kind kind = Kind::Property;
    // The object in the scene that has the property or the component. For RemovedObject, the object that it was under.
    Id64 object{};
    // The component in the scene. Empty for a property of the object itself, such as "name" or "position", and for what
    // was removed.
    Id64 component{};
    // Such as "tint", "enabled", or "properties.speed", which is a property that a script declares.
    std::string property{};
    // What was added or removed, such as "Hat" or "BoxCollider".
    std::string name{};
    // The entry in the scene file, which identifies the difference.
    collie::Value entry{};
};

// In the order of the scene file. What refers to nothing in the prefab is left out.
Result<std::vector<PrefabDifference>> findDifferences(const GameObject& instance);

// A property that an outer prefab changes in a prefab inside it. It is not a difference of the instance itself.
struct InsideChange {
    Id64 object{};     // in the scene
    Id64 component{};  // empty for a property of the object itself
    std::string property{};
    std::string prefab{};  // the path of the prefab that says it
};
// If prefabs on several levels change the same property, the outermost one counts.
Result<std::vector<InsideChange>> findChangesInside(const GameObject& instance);

// What has to change in the scene to remove these differences. Everything else stays, except that all instances are built
// from the current versions of their prefabs.
Result<std::vector<ObjectChange>> changesToRevert(const GameObject& instance, std::span<const PrefabDifference> differences);
// The same without removing any.
Result<std::vector<ObjectChange>> changesToUpdate(const Scene& scene);
// Whether a prefab has changed since an instance was built from it.
bool hasOutdatedInstances(const Scene& scene);

struct AppliedDifferences {
    std::string prefab;  // the new text of its file
    std::vector<PrefabDifference> applied;
    // Those that refer to objects outside of the prefab, which its file cannot do.
    std::vector<PrefabDifference> refused;
};
// The prefabs that a difference can move into. The first is that of the instance, and each of the others is inside the
// one before it.
std::vector<labrador::AssetRef<PrefabAsset>> prefabsOf(const GameObject& instance, const PrefabDifference& difference);
// Moves differences into one of these prefabs, which must be the same for all of them. The scene does not change.
Result<AppliedDifferences> applyDifferences(const GameObject& instance, std::span<const PrefabDifference> differences,
                                            std::size_t level = 0);
// Whether an instance of one prefab can be placed in another, which must not end up inside itself.
Result<void> checkNesting(labrador::AssetManager& assets, const std::string& outer,
                          const labrador::AssetRef<PrefabAsset>& inner);

struct NewPrefab {
    std::string text;  // of its file
    // Properties that are empty in the prefab because they refer to other objects of the scene, such as
    // "Follow.target on \"Arrow\"".
    std::vector<std::string> cleared;
};
// The object and its descendants as a prefab. Instances below the object stay instances.
Result<NewPrefab> makePrefab(const GameObject& object);
// Turns the object into an instance of the prefab that was made from it. Everything keeps its ID.
Result<void> linkToPrefab(GameObject& object, const labrador::AssetRef<PrefabAsset>& prefab);
// Turns an instance into ordinary objects, on every level.
void unlinkFromPrefab(GameObject& instance);

// The content of a prefab file, from a scene with one root that was loaded from one.
Result<std::string> writePrefab(const Scene& scene);

}  // namespace mutt::corgi
