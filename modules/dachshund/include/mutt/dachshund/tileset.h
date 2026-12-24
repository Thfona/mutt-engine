#pragma once

#include <map>
#include <memory>
#include <string>
#include <vector>

#include "mutt/basenji/math.h"
#include "mutt/dalmatian/texture.h"
#include "mutt/labrador/asset_manager.h"

namespace mutt::dachshund {

// What a tileset knows about one tile.
struct Tile {
    enum class Collision { None, Full, Polygon };
    Collision collision = Collision::None;
    // Convex, in pixels from the bottom left of the tile, with Y up.
    std::vector<Vec2> polygon{};
    // Blocks only what lands on its top. The collision above does not matter then.
    bool oneWay = false;
    // Numbers, text, and booleans for scripts.
    std::map<std::string, collie::Value> properties{};
};

// An image that is cut into tiles, numbered from 0, left to right and top to bottom. See docs/specs/dachshund.md §1.
class Tileset {
public:
    static constexpr const char* assetTypeName = "Tileset";
    struct Decoded {
        collie::AssetReference texture;
        dalmatian::PixelSize tileSize;
        int margin = 0;
        int spacing = 0;
        // Only tiles that differ from the default.
        std::map<int, Tile> tiles;
    };

    Tileset(Decoded data, labrador::AssetRef<dalmatian::Texture> texture);

    const labrador::AssetRef<dalmatian::Texture>& texture() const { return texture_; }
    dalmatian::PixelSize tileSize() const { return data_.tileSize; }
    // Empty if the image did not load, because the number is unknown then.
    std::optional<int> tileCount() const { return count_; }
    int columns() const { return columns_; }
    const Tile& tile(int number) const;
    // Only tiles that differ from the default.
    const std::map<int, Tile>& tiles() const { return data_.tiles; }
    // The area of a tile in the image, in pixels from the top left. Empty size for a tile outside the image.
    Rect region(int number) const;
    labrador::AssetMemory memoryUse() const;

private:
    Decoded data_;
    labrador::AssetRef<dalmatian::Texture> texture_;
    int columns_ = 0;
    std::optional<int> count_;
};

// Reads .tileset files.
class TilesetLoader final : public labrador::AssetLoader<Tileset> {
public:
    Result<Tileset::Decoded> decode(std::span<const std::byte> bytes, const collie::Value& settings) override;
    labrador::AssetReferences references(const Tileset::Decoded& decoded) const override {
        return {.assets = {decoded.texture}};
    }
    Result<std::unique_ptr<Tileset>> finalize(Tileset::Decoded decoded, labrador::LoadContext& context) override;
};

}  // namespace mutt::dachshund
