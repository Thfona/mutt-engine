#pragma once

#include <string>
#include <vector>

#include "mutt/corgi/component.h"

namespace mutt::corgi {

// What scripts know as Scene. Present in every world.
class SceneService final : public collie::Reflected {
public:
    explicit SceneService(World& world) : world_(world) {}

    World& world() const { return world_; }
    Handle<GameObject> find(const std::string& name) const;
    std::vector<Handle<GameObject>> findAll(const std::string& name) const;
    Result<Handle<GameObject>> createObject(const std::string& name, Handle<GameObject> parent) const;
    void load(const std::string& path) const;
    Result<void> reload() const;
    std::string path() const;

private:
    World& world_;
};

}  // namespace mutt::corgi
