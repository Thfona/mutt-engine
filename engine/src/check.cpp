#include "mutt/engine/check.h"

#include <chrono>
#include <memory>
#include <set>

#include "mutt/beagle/log.h"
#include "mutt/collie/aliases.h"
#include "mutt/corgi/prefab.h"
#include "mutt/corgi/scene.h"
#include "mutt/engine/engine.h"
#include "mutt/husky/script.h"
#include "mutt/husky/script_service.h"

namespace mutt {
namespace {

// Scripts load as text, so mistakes in them would only show up in the game.
Result<void> check(corgi::World& world, const labrador::AssetRef<husky::ScriptAsset>& script, bool isUsed) {
    MUTT_TRY(husky::checkSyntax(script->source, script.path()));
    return world.service<husky::ScriptService>()->check(script.path(), isUsed);
}

// The scripts that objects in scenes and prefabs have.
std::set<std::string> usedScripts(Engine& engine) {
    labrador::AssetManager& assets = engine.assets();
    std::set<std::string> used;
    const auto addFrom = [&](const collie::Object& file) {
        for (const collie::AssetReference& reference : collie::findAssetReferences(file)) {
            const labrador::AssetEntry* entry = assets.index().find(reference.id);
            const std::string& path = entry ? entry->path : reference.path;
            if (assets.typeOf(path) == husky::ScriptAsset::assetTypeName) {
                used.insert(path);
            }
        }
    };
    for (const auto& [path, entry] : assets.index().entries()) {
        const std::string type = assets.typeOf(path);
        if (type == corgi::SceneAsset::assetTypeName) {
            if (const auto scene = assets.load<corgi::SceneAsset>(path, "the check")) {
                addFrom(scene->file);
            }
        } else if (type == corgi::PrefabAsset::assetTypeName) {
            if (const auto prefab = assets.load<corgi::PrefabAsset>(path, "the check")) {
                addFrom(*prefab->file);
            }
        }
    }
    return used;
}

std::unique_ptr<corgi::World> makeWorld(Engine& engine) {
    using namespace std::chrono_literals;
    auto world = engine.createWorld(corgi::WorldMode::Edit);
    // Also in release builds, because a check has to end.
    world->service<husky::ScriptService>()->setTimeLimit(5s);
    return world;
}

}  // namespace

AssetCheck checkAssets(Engine& engine) {
    labrador::AssetManager& assets = engine.assets();
    const auto world = makeWorld(engine);
    const std::set<std::string> used = usedScripts(engine);
    AssetCheck result;
    for (const auto& [path, entry] : assets.index().entries()) {
        const auto slot = assets.loadUntyped({entry.id, path}, assets.typeOf(path), "the check");
        if (assets.typeOf(path) == husky::ScriptAsset::assetTypeName && slot->isLoaded()) {
            const auto checked = check(*world, labrador::AssetRef<husky::ScriptAsset>(slot), used.contains(path));
            if (!checked && checked.error().code() == ErrorCode::Unavailable) {
                MUTT_LOG_WARN("engine", "{} does not run by itself, so its properties were not checked: {}", path,
                              checked.error().text());
            } else if (!checked) {
                MUTT_LOG_ERROR("engine", "{}", checked.error().text());
                ++result.failed;
            }
        }
        // Failures are remembered.
        if (++result.checked % 64 == 0) {
            assets.collect();
        }
    }
    result.failed += assets.failures().size();
    return result;
}

Result<void> checkScript(Engine& engine, const std::string& path) {
    const auto script = engine.assets().load<husky::ScriptAsset>(path, "the check");
    if (!script) {
        return Error(ErrorCode::NotFound, path + " did not load");
    }
    return check(*makeWorld(engine), script, usedScripts(engine).contains(path));
}

}  // namespace mutt
