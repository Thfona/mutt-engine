#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <tuple>
#include <vector>

#include "mutt/boxer/collider.h"
#include "mutt/dachshund/tileset.h"
#include "mutt/dalmatian/material.h"
#include "mutt/dalmatian/render_list.h"
#include "mutt/dalmatian/sprite_renderer.h"

namespace mutt::dachshund {

// The column increases to the right and the row increases up.
struct Cell {
    std::int32_t x = 0;
    std::int32_t y = 0;
    friend auto operator<=>(const Cell&, const Cell&) = default;
};

// All cells between two corners, which belong to it.
struct CellArea {
    Cell low;
    Cell high;
    // Around two corners in any order.
    static CellArea between(Cell a, Cell b);
    bool contains(Cell cell) const {
        return cell.x >= low.x && cell.x <= high.x && cell.y >= low.y && cell.y <= high.y;
    }
    // The smallest area with both.
    CellArea including(const CellArea& other) const;
    std::int64_t width() const { return std::int64_t{high.x} - low.x + 1; }
    std::int64_t height() const { return std::int64_t{high.y} - low.y + 1; }
    std::int64_t count() const { return width() * height(); }
    friend bool operator==(const CellArea&, const CellArea&) = default;
};

// How a tile lies in its cell: mirrored left to right first, and then turned.
struct TileOrientation {
    bool flipX = false;
    int rotation = 0;  // counterclockwise: 0, 90, 180, or 270
    // What it becomes when the picture of the map around it is mirrored or turned.
    TileOrientation mirroredX() const { return {!flipX, (360 - rotation) % 360}; }
    TileOrientation mirroredY() const { return {!flipX, (540 - rotation) % 360}; }
    TileOrientation turned() const { return {flipX, (rotation + 90) % 360}; }
    friend bool operator==(const TileOrientation&, const TileOrientation&) = default;
};

// A tile as it is placed on a map. -1 is no tile, which has no orientation.
struct PlacedTile {
    int number = -1;
    TileOrientation orientation{};
    PlacedTile() = default;
    // Most tiles are placed as they are.
    PlacedTile(int tile, TileOrientation place = {})
        : number(tile), orientation(tile < 0 ? TileOrientation() : place) {}
    friend bool operator==(const PlacedTile&, const PlacedTile&) = default;
};

// What a cell holds, or shall hold.
struct CellTile {
    Cell cell;
    PlacedTile tile;
    friend bool operator==(const CellTile&, const CellTile&) = default;
};

// The tiles of a chunk as text that groups repeated ones, such as "31x3 -1 991x7 7fr90", in rows from the bottom up. The
// marks say that a tile is mirrored, and how it is turned.
std::string writeTiles(std::span<const PlacedTile> tiles);

// A grid of tiles that is drawn and solid. Cell (0, 0) has its bottom left corner at the position of the object.
// See docs/specs/dachshund.md §2.
class Tilemap final : public boxer::Collider {
public:
    static constexpr int chunkSize = 32;
    static constexpr int empty = -1;

    Tilemap();
    ~Tilemap() override;

    const labrador::AssetRef<Tileset>& tileset() const { return tileset_; }
    void setTileset(labrador::AssetRef<Tileset> tileset);
    // Takes over a new version of the tileset, if there is one.
    void updateTileset();
    // Empty means that the size of a tile in pixels decides.
    const std::optional<Vec2>& cellSize() const { return cellSize_; }
    Result<void> setCellSize(std::optional<Vec2> size);
    const std::string& renderLayer() const { return renderLayer_.name(); }
    void setRenderLayer(std::string layer) { renderLayer_.set(std::move(layer)); }
    int order() const { return order_; }
    void setOrder(int order) { order_ = order; }
    // From the bottom of each row to its foot, for layers that are sorted by height. In the space of the object.
    Vec2 sortOffset() const { return sortOffset_; }
    void setSortOffset(Vec2 offset) { sortOffset_ = offset; }
    // Draws with the shader of a game in place of the engine's own.
    const labrador::AssetRef<dalmatian::MaterialAsset>& material() const { return material_.asset(); }
    void setMaterial(labrador::AssetRef<dalmatian::MaterialAsset> material) { material_.setAsset(std::move(material)); }
    // Changes a value of the material for this component only.
    Result<void> setValue(const std::string& name, const collie::Var& value) { return material_.setValue(name, value); }
    void clearValues() { material_.clearValues(); }
    const dalmatian::MaterialChoice& materialChoice() const { return material_; }

    // The cells as they are written in a file.
    std::shared_ptr<const collie::Value> cells() const;
    Result<void> setCells(std::shared_ptr<const collie::Value> cells);

    // empty for a cell without a tile.
    int getTile(int x, int y) const;
    Result<void> setTile(int x, int y, int tile, const std::optional<TileOrientation>& orientation = {});
    // Empty for a cell without a tile.
    std::optional<TileOrientation> getTileOrientation(int x, int y) const;
    PlacedTile placedTile(Cell cell) const;
    // Changes many cells at once. If one of the tiles is refused, nothing changes.
    Result<void> setTiles(std::span<const CellTile> cells);
    // The same for cells that had these tiles before. The tileset may have become smaller since then.
    void restoreTiles(std::span<const CellTile> cells);
    // Around everything that is not empty.
    std::optional<CellArea> usedArea() const;
    std::tuple<int, int> worldToCell(Vec2 position) const;
    // A value that the tileset gives to the tile in a cell. Null if there is none.
    collie::Var getTileProperty(int x, int y, const std::string& name) const;
    // The cells whose tile has this value, in rows from the bottom up.
    std::vector<Cell> findTiles(const std::string& name, const collie::Var& value) const;

    // For what is calculated from the tiles, such as paths. Grows with every change of a tile, or of what tiles mean.
    std::uint64_t revision() const { return revision_; }
    // The chunks that have changed since then, in any order. Empty if everything has.
    std::optional<std::vector<Cell>> chunksChangedSince(std::uint64_t revision) const;
    // Those that have a tile. Chunk (1, 0) begins at the cell (chunkSize, 0).
    std::vector<Cell> chunks() const;
    // The numbers of the tiles of a chunk, in rows from the bottom up.
    void readChunk(Cell chunk, std::span<int, chunkSize * chunkSize> tiles) const;

    // The size of a cell in world units, without the scale of the object.
    Vec2 usedCellSize() const;
    std::vector<boxer::ColliderShape> shapes() const override;
    std::vector<boxer::ShapeGroup> shapeGroups() const override;
    std::vector<boxer::ColliderShape> shapesIn(std::uint64_t group) const override;

    // Adds the chunks inside the visible area of the world.
    // The key is that of the object. In a layer that is sorted by height, each row is an item of its own, unless the
    // tilemap belongs to a group.
    void draw(const dalmatian::Renderer2D& renderer, const Affine2& matrix, const Rect& visible,
              const dalmatian::SortKey& key,
              dalmatian::RenderList& list) const;
    const dalmatian::LayerName& renderLayerName() const { return renderLayer_; }

    // From 0 to 1. Tiles that cannot be seen are still solid.
    void setOpacity(float opacity);
    float opacity() const { return opacity_; }
    // Whether tiles without a collision shape are solid too.
    void setSolid(bool solid);
    bool isSolid() const { return isSolid_; }
    // For the editor, which dims or hides the other layers while one is painted. 1 changes nothing, and 0 hides the
    // tiles. Never saved.
    void setDimming(float dimming);
    float dimming() const { return dimming_; }

private:
    // The tiles of a chunk that come from the same image, in rows from the bottom up. rows holds where each begins, and
    // the end.
    struct Batch {
        std::size_t part = 0;  // of the tileset
        dalmatian::TexturePlace place;
        std::vector<dalmatian::SpriteInstance> sprites{};
        std::array<std::uint32_t, chunkSize + 1> rows{};
    };
    struct Chunk {
        // The number of the tile, and above it three bits for the orientation.
        std::array<std::int32_t, chunkSize * chunkSize> tiles;
        int used = 0;
        // What was drawn last.
        mutable std::vector<Batch> batches;
        mutable Affine2 matrix;
        mutable Vec2 cellSize;
        mutable bool drawn = false;
        Chunk() { tiles.fill(empty); }
    };

    static Cell chunkOf(Cell cell);
    static std::size_t indexIn(Cell cell);
    // As it is stored.
    std::int32_t codeAt(Cell cell) const;
    Result<void> checkTile(const PlacedTile& tile) const;
    void replace(Cell cell, std::int32_t code);
    bool isUpToDate(const Chunk& chunk) const;
    void rebuildSprites(Cell position, const Chunk& chunk, const Affine2& matrix, Vec2 cellSize) const;
    void forgetSprites();
    // After a change of what each tile means.
    void collisionChanged();

    labrador::AssetRef<Tileset> tileset_;
    std::uint32_t usedVersion_ = 0;
    std::optional<Vec2> cellSize_;
    dalmatian::LayerName renderLayer_;
    int order_ = 0;
    Vec2 sortOffset_;
    dalmatian::MaterialChoice material_;
    float opacity_ = 1.0f;
    float dimming_ = 1.0f;
    bool isSolid_ = false;
    std::map<Cell, Chunk> chunks_;
    std::uint64_t revision_ = 1;
    std::uint64_t wholeRevision_ = 1;  // when everything changed last
    std::map<Cell, std::uint64_t> chunkRevisions_;  // of those that changed after that
    // What is solid. Brought up to date when the simulation asks for the shapes.
    struct Solid;
    const Solid& solid() const;
    std::unique_ptr<Solid> solid_;
};

}  // namespace mutt::dachshund
