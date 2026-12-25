#include "mutt/engine/check.h"

#include "mutt/beagle/log.h"
#include "mutt/engine/engine.h"
#include "mutt/husky/script.h"

namespace mutt {

AssetCheck checkAssets(Engine& engine) {
    labrador::AssetManager& assets = engine.assets();
    AssetCheck result;
    for (const auto& [path, entry] : assets.index().entries()) {
        const auto slot = assets.loadUntyped({entry.id, path}, assets.typeOf(path), "the check");
        // Scripts load as text, so mistakes in them would only show up in the game.
        if (assets.typeOf(path) == husky::ScriptAsset::assetTypeName && slot->isLoaded()) {
            const labrador::AssetRef<husky::ScriptAsset> script(slot);
            if (const auto read = husky::checkSyntax(script->source, path); !read) {
                MUTT_LOG_ERROR("engine", "{}", read.error().text());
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

}  // namespace mutt
