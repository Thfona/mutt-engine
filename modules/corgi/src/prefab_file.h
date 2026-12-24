#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string_view>
#include <vector>

#include "mutt/basenji/id.h"
#include "mutt/collie/value.h"
#include "mutt/corgi/prefab.h"

// Works on the data of files only. See docs/specs/corgi.md §7.3.

namespace mutt::corgi {

// Entries that never appear in files. They tell the reader where an object in an instance came from.
inline constexpr const char* linkKey = "instance";           // on the root: its link to the prefab
inline constexpr const char* prefabIdKey = "prefabId";       // the ID in the prefab, of an object or a component
inline constexpr const char* prefabParentKey = "prefabParent";  // the ID of its parent there

// Only in flat files: how to get to what came from a prefab inside. See flatten.
inline constexpr const char* pathKey = "path";      // the IDs that lead to an object, one for each level
inline constexpr const char* innerKey = "innerId";  // the ID of a component in the innermost prefab
inline constexpr const char* nestedKey = "nested";  // on the root of an instance inside: the asset

inline constexpr std::size_t maximumPrefabLevels = 16;

// The IDs of a list, and an empty ID for anything that is not one. One ID alone counts as a list.
std::vector<Id64> readPath(const collie::Value& value);
// The ID of the object that a path of IDs leads to, which has one ID for each level of prefabs.
Id64 idAt(std::span<const Id64> path);
// The ID that files use for a component of an object in a flat file.
Id64 innerIdOf(const collie::Object& component);

// Empty if the entry is missing or something else.
Id64 idIn(const collie::Object& object, std::string_view key = "id");
const collie::Array& listIn(const collie::Object& object, std::string_view key);
// Sets a property as an override names it, in the data of an object or a component.
void setProperty(collie::Object& owner, bool isComponent, std::string_view name, const collie::Value& value);

// Depends on the content only.
Result<std::uint64_t> versionOf(const collie::Object& file);
// nullptr if there is none.
const collie::Object* findPrefabRoot(const collie::Object& file);
// Checks that the file has one root, which is not an instance itself.
Result<void> checkPrefabFile(const collie::Object& file);

struct Expansion {
    // The root comes first. They have the form of the objects of a scene, with IDs that are unique there.
    std::vector<collie::Object> objects;
    // What matches nothing in the prefab.
    collie::Array unusedOverrides;
    collie::Array unusedAdded;
    collie::Array unusedRemoved;
};

// Builds the objects of an instance from the file of its prefab and the "prefab" entry of a scene file, which may be
// nullptr. The root has the given ID and no parent. Fails if the entry is malformed.
Result<Expansion> expandPrefab(const collie::Object& file, const collie::Object* entry, Id64 instance,
                               std::string_view where);
// The same for an object of a scene or prefab file that is an instance, with what the object itself says about its root.
// Without a file, an empty object takes the place of the instance.
Result<Expansion> expandInstance(const collie::Object& object, const collie::Object* file, Id64 instance,
                                 std::string_view where);
// Checks the entry without its prefab.
Result<void> checkInstance(const collie::Object& entry);

// Replaces the instances in a prefab by their objects, on every level. Everything then has one ID, which is the same
// that idAt calculates from its path, so instances of the result need not know about levels. An outer prefab changes
// what is inside before an instance does, so the outermost change counts. Kept until one of the prefabs changes.
Result<std::shared_ptr<const FlatPrefab>> flatten(labrador::AssetManager& assets,
                                                  const labrador::AssetRef<PrefabAsset>& prefab);

}  // namespace mutt::corgi
