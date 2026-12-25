#include "mutt/corgi/scene_service.h"

#include <format>

#include "mutt/corgi/world.h"

namespace mutt::corgi {

Handle<GameObject> SceneService::find(const std::string& name) const {
    const GameObject* object = world_.findByName(name);
    return object ? object->handle() : Handle<GameObject>{};
}

std::vector<Handle<GameObject>> SceneService::findAll(const std::string& name) const {
    std::vector<Handle<GameObject>> handles;
    for (const auto& scene : world_.scenes()) {
        for (const GameObject* object : scene->findAll(name)) {
            handles.push_back(object->handle());
        }
    }
    return handles;
}

Result<Handle<GameObject>> SceneService::createObject(const std::string& name, Handle<GameObject> parent,
                                                      const std::shared_ptr<LoadedScene>& target) const {
    GameObject* parentObject = world_.find(parent);
    if (parent && !parentObject) {
        return Error(ErrorCode::InvalidArgument, "the parent no longer exists");
    }
    if (target && !target->isLoaded()) {
        return Error(ErrorCode::InvalidArgument, std::format("the scene {} is not loaded", target->path()));
    }
    MUTT_TRY(checkDepth(parentObject));
    Scene& scene = parentObject ? parentObject->scene() : target ? *target->scene() : world_.scene();
    return scene.createObject(name, parentObject)->handle();
}

std::vector<std::shared_ptr<LoadedScene>> SceneService::loaded() const {
    std::vector<std::shared_ptr<LoadedScene>> loaded;
    for (const auto& scene : world_.scenes()) {
        loaded.push_back(scene->loaded());
    }
    return loaded;
}

void SceneService::load(const std::string& path) const {
    world_.requestScene(path);
}

Result<void> SceneService::reload() const {
    if (path().empty()) {
        return Error(ErrorCode::Unavailable, "the current scene was not loaded from a file");
    }
    world_.requestScene(path());
    return {};
}

std::string SceneService::path() const {
    return world_.scene().path();
}

}  // namespace mutt::corgi
