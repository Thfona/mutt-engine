#pragma once

#include <cstddef>
#include <span>
#include <string>
#include <vector>

#include "mutt/collie/value.h"
#include "mutt/labrador/asset_manager.h"

// What is loaded, how much memory it uses, and what holds it. See docs/specs/beagle.md §3.3.

namespace mutt::corgi {

class World;

struct ResourceReport {
    struct Asset {
        std::string path;
        std::string type;
        labrador::AssetMemory memory;
        std::size_t references = 0;
        // Other assets, and properties such as "Player: SpriteRenderer.sprite". Sorted. References that code or a
        // script keeps are only counted.
        std::vector<std::string> holders;
    };
    std::vector<Asset> assets;  // the largest first
    std::vector<labrador::AssetFailure> failures;
    labrador::AssetMemory total;
};

struct ReportedWorld {
    World* world = nullptr;
    // Stands before its objects, to tell worlds apart. May be empty.
    std::string name{};
};

// Between frames.
ResourceReport resourceReport(const labrador::AssetManager& assets, std::span<const ReportedWorld> worlds);

collie::Value toValue(const ResourceReport& report);

}  // namespace mutt::corgi
