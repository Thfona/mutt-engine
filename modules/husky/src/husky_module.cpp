#include "mutt/husky/husky_module.h"

#include "mutt/husky/script.h"
#include "mutt/husky/script_service.h"
#include "runtime.h"

namespace mutt::husky {
namespace {

using collie::Attr;

class ScriptLoader final : public labrador::AssetLoader<ScriptAsset> {
public:
    Result<std::string> decode(std::span<const std::byte> bytes, const collie::Value&) override {
        return std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    }
    Result<std::unique_ptr<ScriptAsset>> finalize(std::string source, labrador::LoadContext&) override {
        return std::make_unique<ScriptAsset>(ScriptAsset{std::move(source)});
    }
};

class GarbageSystem final : public corgi::System {
public:
    corgi::Phase phase() const override { return corgi::Phase::Structure; }
    int order() const override { return 1000; }
    void run(corgi::World& world, const corgi::FrameTime&) override {
        world.service<ScriptService>()->runtime().collectGarbage();
    }
};

}  // namespace

void HuskyModule::registerTypes(collie::TypeRegistry& registry) {
    registry.component<Script>("Script")
        .category("Scripting")
        .description("Runs a Lua script on an object.")
        .property("script", &Script::script, &Script::setScript, Attr::tooltip("The script file"));
}

void HuskyModule::registerLoaders(labrador::AssetManager& assets) {
    assets.addLoader<ScriptAsset>("script", {".lua"}, std::make_unique<ScriptLoader>());
}

void HuskyModule::addSystems(corgi::World& world) {
    // While a scene is only edited, scripts are read for what they declare, but never run on an object (DEC-042).
    world.addService<ScriptService>(world);
    if (!world.isEditMode()) {
        world.addSystem<GarbageSystem>();
    }
}

}  // namespace mutt::husky
