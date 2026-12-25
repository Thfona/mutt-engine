#include <cmath>
#include <format>
#include <memory>
#include <optional>
#include <string>

#include "mutt/corgi/asset_service.h"
#include "mutt/corgi/corgi_module.h"
#include "mutt/corgi/scene_service.h"
#include "prefab_file.h"

namespace mutt::corgi {
namespace {

using collie::Attr;

class SceneLoader final : public labrador::AssetLoader<SceneAsset> {
public:
    explicit SceneLoader(const collie::Migrations& migrations) : migrations_(migrations) {}
    Result<collie::Object> decode(std::span<const std::byte> bytes, const collie::Value&) override {
        const std::string_view text(reinterpret_cast<const char*>(bytes.data()), bytes.size());
        return collie::parseFile(text, "mutt.scene", sceneVersion, &migrations_);
    }
    labrador::AssetReferences references(const collie::Object& file) const override {
        return {.assets = collie::findAssetReferences(file), .contentsOnly = true};
    }
    Result<std::unique_ptr<SceneAsset>> finalize(collie::Object file, labrador::LoadContext&) override {
        return std::make_unique<SceneAsset>(SceneAsset{std::move(file)});
    }

private:
    const collie::Migrations& migrations_;
};

class PrefabLoader final : public labrador::AssetLoader<PrefabAsset> {
public:
    explicit PrefabLoader(const collie::Migrations& migrations) : migrations_(migrations) {}
    Result<collie::Object> decode(std::span<const std::byte> bytes, const collie::Value&) override {
        const std::string_view text(reinterpret_cast<const char*>(bytes.data()), bytes.size());
        MUTT_TRY_ASSIGN(collie::Object file, collie::parseFile(text, "mutt.prefab", sceneVersion, &migrations_));
        MUTT_TRY(checkPrefabFile(file));
        return file;
    }
    labrador::AssetReferences references(const collie::Object& file) const override {
        return {.assets = collie::findAssetReferences(file)};
    }
    // Everything it uses is loaded with it, so that creating an instance during play is quick.
    Result<std::unique_ptr<PrefabAsset>> finalize(collie::Object file, labrador::LoadContext& context) override {
        for (const collie::AssetReference& reference : collie::findAssetReferences(file)) {
            context.preload(reference);
        }
        MUTT_TRY_ASSIGN(const std::uint64_t version, versionOf(file));
        return std::make_unique<PrefabAsset>(
            PrefabAsset{std::make_shared<const collie::Object>(std::move(file)), version});
    }

private:
    const collie::Migrations& migrations_;
};

struct LoadSceneOptions {
    std::optional<bool> activate{};
    std::optional<bool> add{};
};

struct InstantiateOptions {
    std::optional<Vec2> position{};
    std::optional<float> rotation{};
    Handle<GameObject> parent{};
    std::optional<std::shared_ptr<LoadedScene>> scene{};
    std::optional<std::string> name{};
};

struct ReparentOptions {
    bool keepLocal = false;
    std::optional<std::int32_t> index{};
};

template <class... T>
Result<void> checkFinite(T... numbers) {
    if ((std::isfinite(numbers) && ...)) {
        return {};
    }
    return Error(ErrorCode::InvalidArgument,
                 "the position or rotation is infinite or undefined, for example because something was divided by zero");
}

Handle<GameObject> handleOf(const GameObject* object) {
    return object ? object->handle() : Handle<GameObject>{};
}

}  // namespace

void CorgiModule::registerTypes(collie::TypeRegistry& registry) {
    registry.struct_<ReparentOptions>("ReparentOptions")
        .description("How an object gets another parent.")
        .property("keepLocal", &ReparentOptions::keepLocal,
                  Attr::tooltip("Keeps the local transform, which moves the object in the world"))
        .property("index", &ReparentOptions::index,
                  Attr::tooltip("The position among the new siblings, starting at 1. The last by default"));

    registry_ = &registry;
    // Only data of other modules changed. They add their own steps.
    for (const char* format : {"mutt.scene", "mutt.prefab"}) {
        registry.migrations().add(format, 1, [](collie::Value&) -> Result<void> { return {}; });
    }
    registry.struct_<InstantiateOptions>("InstantiateOptions")
        .description("How an instance of a prefab is created.")
        .property("position", &InstantiateOptions::position, Attr::tooltip("In the parent, or in the world without one"))
        .property("rotation", &InstantiateOptions::rotation, Attr::tooltip("In degrees, counterclockwise"))
        .property("parent", &InstantiateOptions::parent, Attr::tooltip("The top level by default"))
        .property("scene", &InstantiateOptions::scene,
                  Attr::tooltip("The scene of an object without a parent. The main scene by default"))
        .property("name", &InstantiateOptions::name, Attr::tooltip("That of the prefab by default"));

    registry.object<LoadedScene>("LoadedScene")
        .description("One of the scenes that are loaded, or were.")
        .property("path", &LoadedScene::path, Attr::tooltip("Empty for a scene that was not loaded from a file"))
        .property("error", &LoadedScene::error, Attr::tooltip("Why the scene did not appear"))
        .method("isLoaded", &LoadedScene::isLoaded, {},
                "Whether its objects exist. They appear in step 6 of the frame, and are gone after it was unloaded.")
        .method("roots", &LoadedScene::roots, {}, "Its objects at the top level, in order, without persistent ones.")
        .method("unload", &LoadedScene::unload, {},
                "Destroys its objects in step 6 of the frame. The last scene cannot be unloaded.");
    registry.struct_<LoadSceneOptions>("LoadSceneOptions")
        .description("How a scene is loaded.")
        .property("add", &LoadSceneOptions::add,
                  Attr::tooltip("Whether the scenes that are loaded already stay. False by default"))
        .property("activate", &LoadSceneOptions::activate,
                  Attr::tooltip("In the background only: whether the scene appears as soon as it is ready. True by "
                                "default"));
    registry.object<SceneLoad>("SceneLoad")
        .description("A scene that is loaded in the background.")
        .property("progress", &SceneLoad::progress, Attr::tooltip("From 0 to 1. Never goes backwards"))
        .property("ready", &SceneLoad::isReady, Attr::tooltip("Whether the scene can appear without waiting"))
        .property("error", &SceneLoad::error, Attr::tooltip("Why the scene will not appear"))
        .property("scene", &SceneLoad::added, Attr::tooltip("The new scene, if it is added to the others"))
        .method("activate", &SceneLoad::activate, {}, "Lets the scene appear, once it is ready.");

    registry.object<GameObject>("GameObject")
        .description("An object in a scene.")
        .property("name", &GameObject::name, &GameObject::setName)
        .property("active", &GameObject::active, &GameObject::setActive, Attr::tooltip("The object's own setting"))
        .property("activeInHierarchy", &GameObject::activeInHierarchy,
                  Attr::tooltip("Whether the object is really active, counting its ancestors"))
        .property("runWhilePaused", &GameObject::runWhilePaused, &GameObject::setRunWhilePaused,
                  Attr::tooltip("Keeps updating during a game pause, together with all descendants"))
        .property("persistent", &GameObject::persistent, &GameObject::setPersistent,
                  Attr::tooltip("Keeps the object and its descendants when the scene changes. Top level only"))
        .property("transform", [](const GameObject& object) { return object.transform().handle(); })
        .property("parent", [](const GameObject& object) { return handleOf(object.parent()); })
        .property(
            "scene",
            [](const GameObject& object) {
                const GameObject* root = &object;
                while (root->parent()) {
                    root = root->parent();
                }
                return root->persistent() ? nullptr : object.scene().loaded();
            },
            Attr::tooltip("The scene that it belongs to, or nil if it is persistent"))
        .method(
            "moveToScene",
            [](GameObject& object, const std::shared_ptr<LoadedScene>& scene) -> Result<void> {
                if (!scene->isLoaded()) {
                    return Error(ErrorCode::InvalidArgument, std::format("the scene {} is not loaded", scene->path()));
                }
                return object.moveToScene(*scene->scene());
            },
            {"scene"}, "Moves an object of the top level to another scene. It is no longer persistent.")
        .method(
            "getChildren",
            [](GameObject& object) {
                std::vector<Handle<GameObject>> children;
                for (const auto& child : object.children()) {
                    children.push_back(child->handle());
                }
                return children;
            },
            {}, "Direct children, in order.")
        .method(
            "findChild",
            [](GameObject& object, const std::string& name) { return handleOf(object.findChild(name)); }, {"name"},
            "The first match among all descendants, or nil.")
        .method(
            "setParent",
            [](GameObject& object, Handle<GameObject> parent, std::optional<ReparentOptions> options) -> Result<void> {
                GameObject* target = object.world().find(parent);
                if (parent && !target) {
                    return Error(ErrorCode::InvalidArgument, "the new parent no longer exists");
                }
                const ReparentOptions chosen = options.value_or(ReparentOptions{});
                if (chosen.index && *chosen.index < 1) {
                    return Error(ErrorCode::InvalidArgument, "the first position is 1");
                }
                return object.setParent(target, chosen.keepLocal ? Keep::Local : Keep::World,
                                        chosen.index ? *chosen.index - 1 : -1);
            },
            {"parent", "options"},
            "Moves the object into another one, or to the top level with nil. It stays where it is in the world.")
        .method("destroy", &GameObject::destroy, {},
                "Destroys the object and its children in step 6 of the frame.");

    registry.component<Transform>("Transform")
        .description("Position, rotation, and scale. Every object has one, which cannot be disabled or destroyed.")
        .property("position", &Transform::position, &Transform::setPosition, Attr::tooltip("In world units"))
        .property("rotation", &Transform::rotation, &Transform::setRotation,
                  Attr::tooltip("In degrees, counterclockwise"))
        .property("scale", &Transform::scale, &Transform::setScale)
        .property("worldPosition", &Transform::worldPosition)
        .property("worldRotation", &Transform::worldRotation)
        .property("worldScale", &Transform::worldScale)
        .method(
            "teleport",
            [](Transform& transform, Vec2 worldPosition) -> Result<void> {
                MUTT_TRY(checkFinite(worldPosition.x, worldPosition.y));
                transform.teleport(worldPosition);
                return {};
            },
            {"worldPosition"},
            "Moves the object without blending, so that it does not streak across the screen.")
        .method("toWorld", &Transform::toWorld, {"point"}, "Converts a point from local to world space.")
        .method("toLocal", &Transform::toLocal, {"point"}, "Converts a point from world to local space.");

    registry.service<SceneService>("Scene")
        .description("The scenes that are loaded. The first one is the main scene.")
        .method("find", &SceneService::find, {"name"}, "The first object with that name in any scene, in tree order, or nil.")
        .method("findAll", &SceneService::findAll, {"name"}, "All objects with that name, in all scenes.")
        .method(
            "createObject",
            [](SceneService& service, const std::string& name, std::optional<Handle<GameObject>> parent,
               std::optional<std::shared_ptr<LoadedScene>> scene) {
                return service.createObject(name, parent.value_or(Handle<GameObject>{}), scene.value_or(nullptr));
            },
            {"name", "parent", "scene"}, "Creates an object. OnCreate runs in step 6 of the frame.")
        .method(
            "instantiate",
            [](SceneService& service, const std::string& path,
               std::optional<InstantiateOptions> options) -> Result<Handle<GameObject>> {
                const InstantiateOptions chosen = options.value_or(InstantiateOptions{});
                const Vec2 position = chosen.position.value_or(Vec2());
                MUTT_TRY(checkFinite(position.x, position.y, chosen.rotation.value_or(0.0f)));
                GameObject* parent = service.world().find(chosen.parent);
                if (chosen.parent && !parent) {
                    return Error(ErrorCode::InvalidArgument, "the parent no longer exists");
                }
                const std::shared_ptr<LoadedScene> scene = chosen.scene.value_or(nullptr);
                if (scene && !scene->isLoaded()) {
                    return Error(ErrorCode::InvalidArgument, std::format("the scene {} is not loaded", scene->path()));
                }
                MUTT_TRY_ASSIGN(const GameObject* object,
                                service.world().instantiate(path, {.position = position,
                                                                   .rotation = chosen.rotation.value_or(0.0f),
                                                                   .parent = parent,
                                                                   .scene = scene ? scene->scene() : nullptr,
                                                                   .name = chosen.name}));
                return object->handle();
            },
            {"path", "options"}, "Creates an instance of a prefab. OnCreate runs in step 6 of the frame.")
        .method(
            "load",
            [](SceneService& service, const std::string& path,
               std::optional<LoadSceneOptions> options) -> std::shared_ptr<LoadedScene> {
                if (options && options->add.value_or(false)) {
                    return service.world().requestAddedScene(path);
                }
                service.load(path);
                return nullptr;
            },
            {"path", "options"},
            "Changes scene in step 6 of the frame. With `add`, the others stay, and the result is the new one.")
        .method("loaded", &SceneService::loaded, {}, "All loaded scenes, in the order in which they were loaded.")
        .method(
            "loadAsync",
            [](SceneService& service, const std::string& path, std::optional<LoadSceneOptions> options) {
                const bool activate = !options || options->activate.value_or(true);
                return options && options->add.value_or(false) ? service.world().addSceneAsync(path, activate)
                                                               : service.world().loadSceneAsync(path, activate);
            },
            {"path", "options"}, "Loads a scene while the current one keeps running, and then changes to it in step 6 of a frame.")
        .method("reload", &SceneService::reload, {}, "Loads the main scene again, in place of all scenes.")
        .method("path", &SceneService::path, {}, "The path of the main scene.");

    using labrador::AssetLoad;
    registry.object<AssetLoad>("AssetLoad")
        .description("Assets that are loaded in the background. They stay loaded while a script keeps this.")
        .property("progress", &AssetLoad::progress, Attr::tooltip("From 0 to 1. Never goes backwards"))
        .property("ready", &AssetLoad::isReady, Attr::tooltip("Whether every asset has loaded or failed"))
        .property("errors", &AssetLoad::errors, Attr::tooltip("What went wrong, once it is ready. Empty if all is well"))
        .method("cancel", &AssetLoad::cancel, {}, "Stops assets that have not finished loading.");
    registry.service<AssetService>("Assets")
        .description("Loads assets ahead of time.")
        .method("loadAsync", &AssetService::loadAsync, {"paths"},
                "Loads assets while the game keeps running, together with those they need.");
}

void CorgiModule::addSystems(World& world) {
    world.addService<AssetService>(world);
    world.addSystem<LoadingSystem>();
}

void CorgiModule::registerLoaders(labrador::AssetManager& assets) {
    assets.addLoader<SceneAsset>("scene", {".scene"}, std::make_unique<SceneLoader>(registry_->migrations()));
    assets.addLoader<PrefabAsset>("prefab", {".prefab"}, std::make_unique<PrefabLoader>(registry_->migrations()));
}

}  // namespace mutt::corgi
