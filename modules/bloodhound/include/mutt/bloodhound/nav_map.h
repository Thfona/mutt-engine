#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

#include "mutt/dachshund/tilemap.h"

namespace mutt::bloodhound {

using dachshund::Cell;
using dachshund::CellArea;

struct SearchOptions {
    int size = 1;  // the unit covers a square of this many cells
    bool diagonal = true;
    bool nearest = false;  // go as near as possible if the target cannot be reached
    std::optional<float> maxCost{};
};

// Cells that follow each other. For a unit of several cells, they are those at its bottom left.
struct CellPath {
    std::vector<Cell> cells;  // where the direction changes, with both ends
    double cost = 0.0;
    bool complete = false;
};

// What can be walked on, and at which cost. A search only reads it, so many can share one. See docs/specs/bloodhound.md §1.
class NavMap {
public:
    // The largest unit, in cells.
    static constexpr int mostSize = 255;

    NavMap() = default;
    // Every cell is blocked at first.
    explicit NavMap(const CellArea& area);

    const std::optional<CellArea>& area() const { return area_; }
    // The cost of a cell, or 0 if it is blocked. Everything outside of the area is.
    float cost(Cell cell) const;
    void setCost(Cell cell, float cost);
    // Must follow after the costs in this area have changed.
    void updateFreeSquares(const CellArea& changed);

    // Whether a unit fits with its bottom left cell here.
    bool fits(Cell cell, int size) const;
    // The cell at the bottom left of a unit whose middle is at a position, measured in cells.
    static Cell cellUnder(Vec2 position, int size);
    // The free cell nearest to a position, at most two cells away.
    std::optional<Cell> freeCellNear(Vec2 position, int size) const;
    // Always the same path among those of equal cost. Empty if there is none.
    std::optional<CellPath> findPath(Cell from, Cell to, const SearchOptions& options,
                                     const std::function<bool()>& cancelled = {}) const;
    // Whether a unit can go straight from one cell to the other.
    bool isClear(Cell from, Cell to, int size) const;

private:
    std::size_t indexOf(Cell cell) const;
    Cell cellAt(std::size_t index) const;
    bool canStep(Cell from, int x, int y, int size) const;
    // The highest cost under a unit.
    float costOf(Cell cell, int size) const;

    std::optional<CellArea> area_;
    std::vector<float> costs_;
    // The side of the largest free square that has its bottom left corner here.
    std::vector<std::uint8_t> free_;
};

}  // namespace mutt::bloodhound
