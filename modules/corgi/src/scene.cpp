#include "mutt/corgi/scene.h"

#include "mutt/corgi/world.h"

namespace mutt::corgi {

Scene::~Scene() = default;

GameObject* Scene::createObject(std::string name, GameObject* parent) {
    return world_.createObject(*this, std::move(name), parent);
}

GameObject* Scene::find(std::string_view name) const {
    for (const auto& root : roots_) {
        if (root->name() == name) {
            return root.get();
        }
        if (GameObject* found = root->findChild(name)) {
            return found;
        }
    }
    return nullptr;
}

std::vector<GameObject*> Scene::findAll(std::string_view name) const {
    std::vector<GameObject*> found;
    for (const auto& root : roots_) {
        forEachInTree(*root, [&](GameObject& object) {
            if (object.name() == name) {
                found.push_back(&object);
            }
        });
    }
    return found;
}

std::size_t Scene::objectCount() const {
    std::size_t count = 0;
    for (const auto& root : roots_) {
        forEachInTree(*root, [&](GameObject&) { ++count; });
    }
    return count;
}

}  // namespace mutt::corgi
