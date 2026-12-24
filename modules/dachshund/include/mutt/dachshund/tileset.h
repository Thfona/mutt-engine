#pragma once

#include <map>
#include <memory>
#include <optional>
#include <span>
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
// It can also be made of other tilesets instead of an image, see §5.6.
class Tileset {
public:
    static constexpr const char* assetTypeName = "Tileset";
    // Numbers of tiles are below this.
    static constexpr int mostTiles = 1 << 24;
    struct DecodedPart {
        int first = 0;
        collie::AssetReference tileset{};
    };
    struct Decoded {
        collie::AssetReference texture;
        dalmatian::PixelSize tileSize;
        int margin = 0;
        int spacing = 0;
        // Only tiles that differ from the default.
        std::map<int, Tile> tiles;
        // Only if it is made of others. They have an image, and this one has none.
        std::vector<DecodedPart> parts;
    };
    // A tileset with an image, and the numbers that its tiles have here.
    struct Part {
        int first = 0;
        int end = mostTiles;  // where the next one begins
        const Tileset& tileset() const { return loaded ? *loaded : *own; }
        // Always leads to the latest version of the part. Empty for a tileset that is its own part.
        labrador::AssetRef<Tileset> loaded{};
        const Tileset* own = nullptr;
    };
    struct Place {
        std::size_t part = 0;
        int number = 0;  // in that part
    };

    Tileset(Decoded data, labrador::AssetRef<dalmatian::Texture> texture);
    // The parts are in the order of their numbers, and none of them is combined itself. Those that did not load are
    // empty.
    Tileset(Decoded data, std::vector<labrador::AssetRef<Tileset>> parts);
    Tileset(const Tileset&) = delete;
    Tileset& operator=(const Tileset&) = delete;

    bool isCombined() const { return !data_.parts.empty(); }
    // Those that could be loaded. A tileset with an image is its own only part.
    std::span<const Part> parts() const { return parts_; }
    // Where a tile comes from. Empty if its number belongs to no part.
    std::optional<Place> placeOf(int number) const;
    // Whether there is a tile with this number. False if the image did not load, because that is unknown then.
    bool contains(int number) const;

    // Empty if it is combined.
    const labrador::AssetRef<dalmatian::Texture>& texture() const { return texture_; }
    dalmatian::PixelSize tileSize() const { return data_.tileSize; }
    // One more than the highest number. Empty if an image did not load, because it is unknown then.
    std::optional<int> tileCount() const { return count_; }
    int columns() const { return columns_; }
    const Tile& tile(int number) const;
    // Only tiles that differ from the default. Empty if it is combined, because they belong to the parts.
    const std::map<int, Tile>& tiles() const { return data_.tiles; }
    // The area of a tile in the image, in pixels from the top left. Empty size for a tile outside the image.
    Rect region(int number) const;
    labrador::AssetMemory memoryUse() const;

private:
    Decoded data_;
    labrador::AssetRef<dalmatian::Texture> texture_;
    int columns_ = 0;
    std::optional<int> count_;
    std::vector<Part> parts_;
};

// Reads .tileset files.
class TilesetLoader final : public labrador::AssetLoader<Tileset> {
public:
    Result<Tileset::Decoded> decode(std::span<const std::byte> bytes, const collie::Value& settings) override;
    labrador::AssetReferences references(const Tileset::Decoded& decoded) const override {
        if (decoded.parts.empty()) {
            return {.assets = {decoded.texture}};
        }
        labrador::AssetReferences found;
        for (const Tileset::DecodedPart& part : decoded.parts) {
            found.assets.push_back(part.tileset);
        }
        return found;
    }
    Result<std::unique_ptr<Tileset>> finalize(Tileset::Decoded decoded, labrador::LoadContext& context) override;
};

}  // namespace mutt::dachshund
