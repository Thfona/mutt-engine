#include "mutt/corgi/asset_service.h"
#include "mutt/corgi/corgi_module.h"
#include "mutt/corgi/scene_service.h"

namespace mutt::corgi {
namespace {

using collie::Attr;

class SceneLoader final : public labrador::AssetLoader<SceneAsset> {
public:
    Result<collie::Object> decode(std::span<const std::byte> bytes, const collie::Value&) override {
        const std::string_view text(reinterpret_cast<const char*>(bytes.data()), bytes.size());
        return collie::parseFile(text, "mutt.scene", sceneVersion);
    }
    labrador::AssetReferences references(const collie::Object& file) const override {
        return {.assets = collie::findAssetReferences(file), .contentsOnly = true};
    }
    Result<std::unique_ptr<SceneAsset>> finalize(collie::Object file, labrador::LoadContext&) override {
        return std::make_unique<SceneAsset>(SceneAsset{std::move(file)});
    }
};

struct ReparentOptions {
    bool keepLocal = false;
    std::optional<std::int32_t> index{};
};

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

    registry.object<GameObject>("GameObject")
        .description("An object in a scene.")
        .property("name", &GameObject::name, &GameObject::setName)
        .property("active", &GameObject::active, &GameObject::setActive, Attr::tooltip("The object's own setting"))
        .property("activeInHierarchy", &GameObject::activeInHierarchy,
                  Attr::tooltip("Whether the object is really active, counting its ancestors"))
        .property("runWhilePaused", &GameObject::runWhilePaused, &GameObject::setRunWhilePaused,
                  Attr::tooltip("Keeps updating during a game pause, together with all descendants"))
        .property("transform", [](const GameObject& object) { return object.transform().handle(); })
        .property("parent", [](const GameObject& object) { return handleOf(object.parent()); })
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
        .method("teleport", &Transform::teleport, {"worldPosition"},
                "Moves the object without blending, so that it does not streak across the screen.")
        .method("toWorld", &Transform::toWorld, {"point"}, "Converts a point from local to world space.")
        .method("toLocal", &Transform::toLocal, {"point"}, "Converts a point from world to local space.");

    registry.service<SceneService>("Scene")
        .description("The current scene.")
        .method("find", &SceneService::find, {"name"}, "The first object with that name in tree order, or nil.")
        .method("findAll", &SceneService::findAll, {"name"}, "All objects with that name.")
        .method(
            "createObject",
            [](SceneService& service, const std::string& name, std::optional<Handle<GameObject>> parent) {
                return service.createObject(name, parent.value_or(Handle<GameObject>{}));
            },
            {"name", "parent"}, "Creates an object. OnCreate runs in step 6 of the frame.")
        .method("load", &SceneService::load, {"path"}, "Changes scene in step 6 of the frame.")
        .method("reload", &SceneService::reload, {}, "Loads the current scene again.")
        .method("path", &SceneService::path, {}, "The path of the current scene.");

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
    assets.addLoader<SceneAsset>("scene", {".scene"}, std::make_unique<SceneLoader>());
}

}  // namespace mutt::corgi
