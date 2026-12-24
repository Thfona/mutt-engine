#pragma once

#include <memory>
#include <unordered_map>
#include <utility>

#include "mutt/corgi/world.h"
#include "mutt/dachshund/tilemap.h"

namespace mutt::shepherd {

// The objects that the panels show: those of the open scene, or those of the running game. Objects are tracked by file
// ID, because one that is deleted and restored gets a new handle. The running game has the same IDs as the scene that it
// was started from.
class SceneObjects {
public:
    explicit SceneObjects(std::unique_ptr<corgi::World> world) : world_(std::move(world)) {}
    SceneObjects(const SceneObjects&) = delete;
    SceneObjects& operator=(const SceneObjects&) = delete;

    corgi::World& world() const { return *world_; }
    corgi::Scene& scene() const { return world_->scene(); }
    // nullptr if there is none with this ID. If the running game has loaded a scene twice, the first one counts.
    corgi::GameObject* find(Id64 id) const;

protected:
    // Shows the objects of another world, and returns the one before.
    std::unique_ptr<corgi::World> exchange(std::unique_ptr<corgi::World> world) {
        byId_.clear();
        return std::exchange(world_, std::move(world));
    }

private:
    std::unique_ptr<corgi::World> world_;
    mutable std::unordered_map<Id64, Handle<corgi::GameObject>> byId_;
};

// nullptr if there is no such component.
corgi::Component* findComponent(const SceneObjects& scene, Id64 object, Id64 component);
dachshund::Tilemap* findTilemap(const SceneObjects& scene, Id64 object, Id64 component);

}  // namespace mutt::shepherd
