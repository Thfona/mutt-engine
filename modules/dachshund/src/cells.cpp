#include "mutt/dachshund/cells.h"

#include <algorithm>
#include <cstdlib>
#include <unordered_set>

namespace mutt::dachshund {
namespace {

struct CellHash {
    std::size_t operator()(Cell cell) const {
        const std::uint64_t bits =
            (std::uint64_t{static_cast<std::uint32_t>(cell.x)} << 32) | static_cast<std::uint32_t>(cell.y);
        return static_cast<std::size_t>((bits * 0x9E3779B97F4A7C15u) >> 16);
    }
};

}  // namespace

std::vector<Cell> cellsInLine(Cell from, Cell to) {
    const std::int64_t width = std::abs(std::int64_t{to.x} - from.x);
    const std::int64_t height = std::abs(std::int64_t{to.y} - from.y);
    const std::int64_t steps = std::max(width, height);
    std::vector<Cell> cells;
    cells.reserve(static_cast<std::size_t>(steps) + 1);
    const int right = to.x > from.x ? 1 : -1;
    const int up = to.y > from.y ? 1 : -1;
    std::int64_t error = width - height;
    Cell cell = from;
    for (std::int64_t i = 0; i <= steps; ++i) {
        cells.push_back(cell);
        const std::int64_t twice = 2 * error;
        if (twice > -height && cell.x != to.x) {
            error -= height;
            cell.x += right;
        }
        if (twice < width && cell.y != to.y) {
            error += width;
            cell.y += up;
        }
    }
    return cells;
}

std::vector<Cell> cellsInRect(const CellArea& area) {
    std::vector<Cell> cells;
    cells.reserve(static_cast<std::size_t>(area.count()));
    for (std::int64_t y = area.low.y; y <= area.high.y; ++y) {
        for (std::int64_t x = area.low.x; x <= area.high.x; ++x) {
            cells.push_back({static_cast<std::int32_t>(x), static_cast<std::int32_t>(y)});
        }
    }
    return cells;
}

std::optional<std::vector<Cell>> connectedCells(const Tilemap& tilemap, Cell start, const CellArea& area,
                                                std::size_t limit) {
    std::vector<Cell> cells;
    if (!area.contains(start)) {
        return cells;
    }
    const int tile = tilemap.getTile(start.x, start.y);
    std::unordered_set<Cell, CellHash> seen{start};
    cells.push_back(start);
    // The result is also the list of cells whose neighbours are still to be looked at.
    for (std::size_t i = 0; i < cells.size(); ++i) {
        if (cells.size() > limit) {
            return std::nullopt;
        }
        const Cell cell = cells[i];
        // Written so that nothing is added at the largest numbers.
        const auto visit = [&](bool inside, std::int32_t x, std::int32_t y) {
            if (inside && tilemap.getTile(x, y) == tile && seen.insert({x, y}).second) {
                cells.push_back({x, y});
            }
        };
        visit(cell.x > area.low.x, cell.x > area.low.x ? cell.x - 1 : cell.x, cell.y);
        visit(cell.x < area.high.x, cell.x < area.high.x ? cell.x + 1 : cell.x, cell.y);
        visit(cell.y > area.low.y, cell.x, cell.y > area.low.y ? cell.y - 1 : cell.y);
        visit(cell.y < area.high.y, cell.x, cell.y < area.high.y ? cell.y + 1 : cell.y);
    }
    return cells;
}

}  // namespace mutt::dachshund
