#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

#include "mutt/basenji/id.h"
#include "mutt/collie/value.h"
#include "mutt/labrador/asset_manager.h"

// See docs/specs/corgi.md §7.3.

namespace mutt::corgi {

struct PrefabAsset;

// The content of a prefab in which the instances of other prefabs are replaced by their objects.
struct FlatPrefab {
    std::shared_ptr<const collie::Object> file;
    std::uint64_t version = 0;  // the same for files with the same content, and never 0
    std::size_t levels = 1;     // of prefabs, with this one
    // The prefabs inside, on every level, with the version that was used. 0 if one did not load.
    std::vector<std::pair<labrador::AssetRef<PrefabAsset>, std::uint64_t>> parts;
};

// The content of a .prefab file. It has the structure of a scene with exactly one root.
struct PrefabAsset {
    static constexpr const char* assetTypeName = "Prefab";
    using Decoded = collie::Object;
    std::shared_ptr<const collie::Object> file;
    // The same for files with the same content, and never 0.
    std::uint64_t version = 0;
    labrador::AssetMemory memoryUse() const;
    // Built when it is needed. See flatten in prefab_file.h.
    mutable std::shared_ptr<const FlatPrefab> flat{};
};

// What the root object of an instance knows in edit mode, where instances keep their link to the prefab.
struct PrefabLink {
    labrador::AssetRef<PrefabAsset> asset;
    // With the prefabs inside it, see FlatPrefab. nullptr if the prefab did not load. The instance is then an empty object that keeps its entry in the file.
    std::shared_ptr<const collie::Object> file;
    std::uint64_t version = 0;  // of that file
    // Entries of the file that match nothing in the prefab. They are kept until someone removes them.
    collie::Array unusedOverrides;
    collie::Array unusedAdded;
    collie::Array unusedRemoved;
};

// The ID of an object or component of an instance, from its ID in the prefab. The same every time, and different for each
// instance, so that every object of a scene has an ID of its own.
Id64 idInInstance(Id64 instance, Id64 inPrefab);
// The opposite: the ID that something needs in the prefab to have this one in the instance.
Id64 idInPrefab(Id64 instance, Id64 inInstance);

}  // namespace mutt::corgi
