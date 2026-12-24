#pragma once

#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "mutt/corgi/game_object.h"
#include "mutt/corgi/loaded_scene.h"
#include "mutt/corgi/prefab.h"
#include "mutt/labrador/asset_manager.h"

namespace mutt::corgi {

// Owns a tree of objects. See docs/specs/corgi.md §1.
class Scene final {
public:
    ~Scene();
    Scene(const Scene&) = delete;
    Scene& operator=(const Scene&) = delete;

    World& world() const { return world_; }
    // Empty for a scene that was not loaded from a file.
    const std::string& path() const { return path_; }

    // The handle works immediately. During play, OnCreate runs in step 6 of the frame.
    GameObject* createObject(std::string name = "GameObject", GameObject* parent = nullptr);

    std::span<const std::unique_ptr<GameObject>> roots() const { return roots_; }
    // The first object with this name, in tree order.
    GameObject* find(std::string_view name) const;
    std::vector<GameObject*> findAll(std::string_view name) const;
    std::size_t objectCount() const;
    // What scripts see of this scene.
    const std::shared_ptr<LoadedScene>& loaded() const { return loaded_; }

private:
    friend class GameObject;
    friend class World;
    friend struct PrefabEdits;
    friend struct SceneReader;
    friend struct SceneWriter;

    Scene(World& world, std::string path, std::shared_ptr<LoadedScene> loaded = nullptr);

    World& world_;
    std::string path_;
    std::shared_ptr<LoadedScene> loaded_;
    std::vector<std::unique_ptr<GameObject>> roots_;
    // A scene that is being loaded is not live yet: its objects are not known to systems.
    bool live_ = false;
};

// The content of a .scene file, checked for its format and version only.
struct SceneAsset {
    static constexpr const char* assetTypeName = "Scene";
    using Decoded = collie::Object;
    collie::Object file;
    labrador::AssetMemory memoryUse() const;
};

// Prefabs have the same structure, and the same version.
// 2: the tiles of a tilemap are text (docs/specs/dachshund.md §5.5).
inline constexpr int sceneVersion = 2;

// See docs/specs/corgi.md §6. The text is the same every time for the same scene.
Result<std::string> writeScene(const Scene& scene);

}  // namespace mutt::corgi
