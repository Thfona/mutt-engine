#pragma once

#include <memory>
#include <string>
#include <vector>

#include "mutt/shepherd/document.h"

// Makes a prefab and tilesets from a map of the Tiled editor. See docs/specs/dachshund.md §5.7.

namespace mutt::shepherd {

struct TiledOutput;

// What an import would do. Nothing is written until importTiledMap.
struct TiledPlan {
    std::string prefab;  // the path of the prefab in the project
    // Files that will be replaced although this map did not make them, or someone has changed them since then.
    std::vector<std::string> changed;
    // Lists what the engine cannot use, and leaves out. Empty if there is nothing.
    std::string warning;
    std::shared_ptr<const std::vector<TiledOutput>> outputs;
};

// Reads the map and everything it needs. Fails if it uses something that the engine does not support. The map is a file
// anywhere on the computer, and the prefab a path in the project, whose file does not have to exist.
Result<TiledPlan> planTiledImport(const Document& document, const std::string& mapFile, const std::string& prefab);
// Writes the files as one undo step.
Result<void> importTiledMap(Document& document, const TiledPlan& plan);

// The path in the project for the prefab of a map.
std::string prefabForMap(const std::string& mapFile, const std::string& folder);
// The map that a prefab was made of, as the full path of its file. Empty if it was made in another way.
std::string mapOfPrefab(const Document& document, const std::string& prefab);

}  // namespace mutt::shepherd
