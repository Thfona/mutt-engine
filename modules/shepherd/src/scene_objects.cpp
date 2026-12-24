#include "mutt/shepherd/scene_objects.h"

namespace mutt::shepherd {

using corgi::GameObject;

GameObject* SceneObjects::find(Id64 id) const {
    const auto lookUp = [&]() -> GameObject* {
        const auto it = byId_.find(id);
        GameObject* object = it != byId_.end() ? world_->find(it->second) : nullptr;
        return object && !object->isDestroyed() && object->fileId() == id ? object : nullptr;
    };
    if (GameObject* object = lookUp()) {
        return object;
    }
    byId_.clear();
    for (const auto& scene : world_->scenes()) {
        for (const auto& root : scene->roots()) {
            forEachInTree(*root, [&](GameObject& object) { byId_.emplace(object.fileId(), object.handle()); });
        }
    }
    return lookUp();
}

corgi::Component* findComponent(const SceneObjects& scene, Id64 object, Id64 component) {
    if (const GameObject* found = scene.find(object)) {
        for (corgi::Component* candidate : found->allComponents()) {
            if (candidate->fileId() == component && !candidate->isDestroyed()) {
                return candidate;
            }
        }
    }
    return nullptr;
}

dachshund::Tilemap* findTilemap(const SceneObjects& scene, Id64 object, Id64 component) {
    return dynamic_cast<dachshund::Tilemap*>(findComponent(scene, object, component));
}

}  // namespace mutt::shepherd
