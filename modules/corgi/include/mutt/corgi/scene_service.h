#pragma once

#include <memory>
#include <string>
#include <vector>

#include "mutt/corgi/component.h"
#include "mutt/corgi/loaded_scene.h"

namespace mutt::corgi {

// What scripts know as Scene. Present in every world.
class SceneService final : public collie::Reflected {
public:
    explicit SceneService(World& world) : world_(world) {}

    World& world() const { return world_; }
    Handle<GameObject> find(const std::string& name) const;
    std::vector<Handle<GameObject>> findAll(const std::string& name) const;
    // Without a parent, the object goes to the given scene, or to the main one.
    Result<Handle<GameObject>> createObject(const std::string& name, Handle<GameObject> parent,
                                            const std::shared_ptr<LoadedScene>& scene = nullptr) const;
    void load(const std::string& path) const;
    // In the order in which they were loaded.
    std::vector<std::shared_ptr<LoadedScene>> loaded() const;
    Result<void> reload() const;
    std::string path() const;

private:
    World& world_;
};

}  // namespace mutt::corgi
