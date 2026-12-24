#pragma once

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "mutt/dachshund/cells.h"
#include "mutt/shepherd/command.h"

// Painting tilemaps. See docs/specs/shepherd.md §4.6.

namespace mutt::shepherd {

enum class TileTool { Brush, Eraser, Rectangle, Fill, Pick };

// One tile or several that are painted together, in rows from the bottom up. An empty cell leaves the map as it is.
struct TileBlock {
    int width = 1;
    int height = 1;
    std::vector<dachshund::PlacedTile> tiles = {0};

    // Repeats itself in every direction.
    const dachshund::PlacedTile& at(std::int64_t x, std::int64_t y) const;
    void mirrorX();
    void mirrorY();
    // Counterclockwise.
    void turn();
    // Whether there is anything to paint with.
    bool isEmpty() const;
    friend bool operator==(const TileBlock&, const TileBlock&) = default;
};

// Of the palette, where tiles are numbered from the top left. The corners can be given in any order. The palette can be a
// part of a tileset, whose numbers begin at `start`.
TileBlock blockOfPalette(int first, int last, int columns, int start = 0);
// Of the map.
TileBlock blockOfMap(const dachshund::Tilemap& tilemap, const dachshund::CellArea& area);

// One Tilemap component of a scene.
struct TileLayer {
    Id64 object{};
    Id64 component{};
    std::string name{};
    friend bool operator==(const TileLayer&, const TileLayer&) = default;
};
// In the order of the Hierarchy. Two on one object have a number.
std::vector<TileLayer> tileLayers(const SceneObjects& scene);

// Adds a layer that fits to another one: a child of the same parent, with the same tileset, cells of the same size, and a
// higher drawing order. If the other one is at the top level, the new layer becomes its child, so that both move together.
Result<TileLayer> addTileLayer(Document& document, const TileLayer& other);
// The first layer of a new map, as a child of a new object.
Result<TileLayer> addTilemap(Document& document, const std::string& tileset, Vec2 position);

// From pressing the button until it is released. The map changes at once, and commit makes one undo step of it. Without
// commit, everything is as before.
class TileStroke {
public:
    // Rectangles and fills with more cells are refused.
    static constexpr std::int64_t mostCells = 250'000;

    // The visible area is where a fill of an empty area ends, together with the used one. Picking does not change the map.
    TileStroke(Document& document, const TileLayer& layer, TileTool tool, TileBlock block, dachshund::Cell start,
               const dachshund::CellArea& visible);
    // The pointer is over this cell now.
    void moveTo(dachshund::Cell cell);
    Result<void> commit();
    void cancel();

    TileTool tool() const { return tool_; }
    // What a rectangle covers, or what is picked.
    dachshund::CellArea area() const { return dachshund::CellArea::between(start_, last_); }

private:
    void stamp(dachshund::Cell cell);
    void drawRectangle();
    void fill(const dachshund::CellArea& visible);
    void set(const std::vector<dachshund::CellTile>& cells);

    Document& document_;
    TileLayer layer_;
    TileTool tool_;
    TileBlock block_;
    dachshund::Cell start_;
    dachshund::Cell last_;
    // What was under the rectangle.
    std::vector<dachshund::CellTile> covered_;
    std::optional<Error> error_;
    std::unique_ptr<CommandScope> edit_;  // not for picking
};

}  // namespace mutt::shepherd
