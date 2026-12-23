#include "outlines.h"

#include <algorithm>
#include <array>

namespace mutt::dachshund {
namespace {

// Right, up, left, down. Turning left is one more.
constexpr std::array<Cell, 4> directions{{{1, 0}, {0, 1}, {-1, 0}, {0, -1}}};

Cell operator+(Cell a, Cell b) { return {a.x + b.x, a.y + b.y}; }

// Drops corners where the outline goes straight on.
Outlines::Loop withoutStraightCorners(const Outlines::Loop& loop) {
    Outlines::Loop result;
    for (std::size_t i = 0; i < loop.size(); ++i) {
        const Cell before = loop[(i + loop.size() - 1) % loop.size()];
        const Cell after = loop[(i + 1) % loop.size()];
        // Neighbours are one unit apart, so two steps along one axis are straight.
        if (before.x != after.x && before.y != after.y) {
            result.push_back(loop[i]);
        }
    }
    return result;
}

}  // namespace

void Outlines::set(Cell cell, bool solid) {
    const auto it = solid_.find(cell);
    if (solid == (it != solid_.end())) {
        return;
    }
    if (solid) {
        solid_.emplace(cell, 0);
    } else {
        groups_.erase(it->second);
        solid_.erase(it);
    }
    changed_.push_back(cell);
}

void Outlines::clear() {
    solid_.clear();
    groups_.clear();
    changed_.clear();
}

void Outlines::update() {
    // A group with a higher number was made in this call.
    const int firstNew = nextGroup_;
    std::vector<Cell> group;
    const auto refresh = [&](Cell start) {
        const auto first = solid_.find(start);
        if (first == solid_.end() || first->second >= firstNew) {
            return;
        }
        const int id = nextGroup_++;
        group.clear();
        const auto visit = [&](std::unordered_map<Cell, int, CellHash>::iterator it) {
            groups_.erase(it->second);
            it->second = id;
            group.push_back(it->first);
        };
        visit(first);
        for (std::size_t i = 0; i < group.size(); ++i) {
            for (const Cell direction : directions) {
                const auto it = solid_.find(group[i] + direction);
                if (it != solid_.end() && it->second != id) {
                    visit(it);
                }
            }
        }
        groups_[id] = trace(group, [&](Cell cell) { return solid_.contains(cell); });
    };
    for (const Cell cell : changed_) {
        refresh(cell);
        for (const Cell direction : directions) {
            refresh(cell + direction);
        }
    }
    changed_.clear();
}

std::vector<Outlines::Loop> Outlines::trace(std::vector<Cell> cells, const std::function<bool(Cell)>& solid) {
    // The result does not depend on the order in which the cells were found.
    std::ranges::sort(cells);
    // For each corner, a bit for each direction in which an edge leaves it.
    std::unordered_map<Cell, unsigned, CellHash> edges;
    for (const Cell cell : cells) {
        if (!solid(cell + Cell{0, -1})) edges[cell] |= 1u << 0;
        if (!solid(cell + Cell{1, 0})) edges[cell + Cell{1, 0}] |= 1u << 1;
        if (!solid(cell + Cell{0, 1})) edges[cell + Cell{1, 1}] |= 1u << 2;
        if (!solid(cell + Cell{-1, 0})) edges[cell + Cell{0, 1}] |= 1u << 3;
    }

    std::vector<Loop> loops;
    std::unordered_map<Cell, std::size_t, CellHash> places;  // where each corner is in the path
    for (const Cell start : cells) {
        const auto first = edges.find(start);
        if (first == edges.end() || (first->second & 1u) == 0) {
            continue;  // every outline has an edge to the right, so it is found from there
        }
        Loop path;
        places.clear();
        Cell corner = start;
        unsigned direction = 0;
        do {
            edges[corner] &= ~(1u << direction);
            places[corner] = path.size();
            path.push_back(corner);
            corner = corner + directions[direction];
            if (const auto it = places.find(corner); it != places.end()) {
                // Back at a corner. What lies between is an outline of its own, so none touches itself.
                const auto begin = path.begin() + static_cast<std::ptrdiff_t>(it->second);
                const Loop closed(begin, path.end());
                loops.push_back(withoutStraightCorners(closed));
                for (const Cell passed : closed) {
                    places.erase(passed);
                }
                path.erase(begin, path.end());
            }
            // Prefers to turn left, which stays at the same tile. As many edges leave a corner as lead to it.
            const unsigned leaving = edges[corner];
            for (const unsigned turn : {direction + 1, direction, direction + 3}) {
                if ((leaving & (1u << (turn % 4))) != 0) {
                    direction = turn % 4;
                    break;
                }
            }
        } while (!path.empty());
    }
    return loops;
}

}  // namespace mutt::dachshund
