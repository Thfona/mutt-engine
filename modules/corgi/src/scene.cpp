#include "mutt/corgi/scene.h"

#include "mutt/corgi/world.h"

namespace mutt::corgi {

Scene::Scene(World& world, std::string path, std::shared_ptr<LoadedScene> loaded)
    : world_(world), path_(std::move(path)), loaded_(loaded ? std::move(loaded) : std::make_shared<LoadedScene>(path_)) {}

Scene::~Scene() {
    if (loaded_->scene_ == this) {
        loaded_->scene_ = nullptr;
    }
}

std::vector<Handle<GameObject>> LoadedScene::roots() const {
    std::vector<Handle<GameObject>> roots;
    if (scene_) {
        for (const auto& root : scene_->roots()) {
            if (!root->persistent()) {
                roots.push_back(root->handle());
            }
        }
    }
    return roots;
}

Result<void> LoadedScene::unload() {
    if (!scene_) {
        unloading_ = true;
        return {};
    }
    return scene_->world().unloadScene(*this);
}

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
