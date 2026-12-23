#pragma once

#include <functional>
#include <map>
#include <unordered_map>
#include <vector>

#include "mutt/dachshund/tilemap.h"

namespace mutt::dachshund {

struct CellHash {
    std::size_t operator()(Cell cell) const {
        const std::uint64_t bits =
            (std::uint64_t{static_cast<std::uint32_t>(cell.x)} << 32) | static_cast<std::uint32_t>(cell.y);
        return static_cast<std::size_t>((bits * 0x9E3779B97F4A7C15u) >> 16);
    }
};

// Merges solid cells into outlines, so that there are no seams between them. See docs/specs/dachshund.md §4.
class Outlines {
public:
    using Loop = std::vector<Cell>;  // corners of cells, with the solid side on the left

    // Whether a cell is completely solid.
    void set(Cell cell, bool solid);
    void clear();
    // Recalculates only connected groups that changed.
    void update();

    // Every closed outline. Each has at least four corners, and none touches itself.
    template <class Function>
    void each(Function&& function) const {
        for (const auto& [id, loops] : groups_) {
            for (const Loop& loop : loops) {
                function(loop);
            }
        }
    }

private:
    static std::vector<Loop> trace(std::vector<Cell> cells, const std::function<bool(Cell)>& solid);

    std::unordered_map<Cell, int, CellHash> solid_;  // the group of each solid cell
    std::map<int, std::vector<Loop>> groups_;
    std::vector<Cell> changed_;
    int nextGroup_ = 1;
};

}  // namespace mutt::dachshund
