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
#include "mutt/dalmatian/render_list.h"
#include "mutt/dalmatian/sprite_renderer.h"

namespace mutt::dachshund {

class Outlines;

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

// What a cell holds, or shall hold.
struct CellTile {
    Cell cell;
    int tile = -1;
    friend bool operator==(const CellTile&, const CellTile&) = default;
};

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

    // The cells as they are written in a file.
    std::shared_ptr<const collie::Value> cells() const;
    Result<void> setCells(std::shared_ptr<const collie::Value> cells);

    // empty for a cell without a tile.
    int getTile(int x, int y) const;
    Result<void> setTile(int x, int y, int tile);
    // Changes many cells at once. If one of the tiles is refused, nothing changes.
    Result<void> setTiles(std::span<const CellTile> cells);
    // The same for cells that had these tiles before. The tileset may have become smaller since then.
    void restoreTiles(std::span<const CellTile> cells);
    // Around everything that is not empty.
    std::optional<CellArea> usedArea() const;
    std::tuple<int, int> worldToCell(Vec2 position) const;

    // The size of a cell in world units, without the scale of the object.
    Vec2 usedCellSize() const;
    std::vector<boxer::ColliderShape> shapes() const override;

    // Adds the chunks inside the visible area of the world.
    void draw(const Affine2& matrix, const Rect& visible, int layer, dalmatian::RenderList& list) const;
    const dalmatian::LayerName& renderLayerName() const { return renderLayer_; }

    // For the editor, which dims or hides the other layers while one is painted. 0 hides the tiles. Never saved.
    void setOpacity(float opacity);
    float opacity() const { return opacity_; }

private:
    struct Chunk {
        std::array<std::int32_t, chunkSize * chunkSize> tiles;
        int used = 0;
        // What was drawn last, in rows from the bottom up. rows holds where each begins, and the end.
        mutable std::vector<dalmatian::SpriteInstance> sprites;
        mutable std::array<std::uint32_t, chunkSize + 1> rows{};
        mutable Affine2 matrix;
        mutable Vec2 cellSize;
        mutable dalmatian::TexturePlace place;
        mutable bool drawn = false;
        Chunk() { tiles.fill(empty); }
    };

    static Cell chunkOf(Cell cell);
    static std::size_t indexIn(Cell cell);
    int tileAt(Cell cell) const;
    Result<void> checkTile(int tile) const;
    void replace(Cell cell, int tile);
    Tile::Collision collisionOf(int tile) const;
    void rebuildSprites(Cell position, const Chunk& chunk, const Affine2& matrix, Vec2 cellSize) const;
    void forgetSprites();

    labrador::AssetRef<Tileset> tileset_;
    std::uint32_t usedVersion_ = 0;
    std::optional<Vec2> cellSize_;
    dalmatian::LayerName renderLayer_;
    int order_ = 0;
    float opacity_ = 1.0f;
    std::map<Cell, Chunk> chunks_;
    // Brought up to date when the simulation asks for the shapes.
    std::unique_ptr<Outlines> outlines_;
};

}  // namespace mutt::dachshund
