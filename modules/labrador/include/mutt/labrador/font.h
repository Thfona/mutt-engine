#pragma once

#include <cstddef>
#include <vector>

#include "mutt/labrador/asset_manager.h"

namespace mutt::labrador {

// A font file that was checked but is not drawn until M2 (DEC-028).
struct Font {
    static constexpr const char* assetTypeName = "Font";
    using Decoded = std::vector<std::byte>;

    std::vector<std::byte> bytes;
};

// Adds the loaders that belong to Labrador itself.
void registerLoaders(AssetManager& assets);

}  // namespace mutt::labrador
