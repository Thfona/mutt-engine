#pragma once

#include <cstdint>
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

// Empty if the entry is missing or something else.
Id64 idIn(const collie::Object& object, std::string_view key = "id");
const collie::Array& listIn(const collie::Object& object, std::string_view key);
// Sets a property as an override names it, in the data of an object or a component.
void setProperty(collie::Object& owner, bool isComponent, std::string_view name, const collie::Value& value);

// Depends on the content only.
Result<std::uint64_t> versionOf(const collie::Object& file);
// nullptr if there is none.
const collie::Object* findPrefabRoot(const collie::Object& file);
// Checks that the file has one root and no other prefabs.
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
// Checks the entry without its prefab.
Result<void> checkInstance(const collie::Object& entry);

}  // namespace mutt::corgi
