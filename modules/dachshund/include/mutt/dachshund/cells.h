#pragma once

#include <cstddef>
#include <optional>
#include <vector>

#include "mutt/dachshund/tilemap.h"

// The shapes that the tile tools of the editor paint. See docs/specs/dachshund.md §5.2.

namespace mutt::dachshund {

// A straight line without gaps, with both ends.
std::vector<Cell> cellsInLine(Cell from, Cell to);

// Every cell of an area, in rows from the bottom up. Check CellArea::count first, because an area can be huge.
std::vector<Cell> cellsInRect(const CellArea& area);

// The cell and every cell that is connected to it over cells with the same tile, but not over corners. Stays inside the
// area. Empty if the start is outside, and nothing at all if there would be more than the limit.
std::optional<std::vector<Cell>> connectedCells(const Tilemap& tilemap, Cell start, const CellArea& area,
                                                std::size_t limit);

}  // namespace mutt::dachshund
