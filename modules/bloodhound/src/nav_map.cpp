#include "mutt/bloodhound/nav_map.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <queue>
#include <utility>

namespace mutt::bloodhound {
namespace {

constexpr double diagonalCost = 1.4142135623730951;

struct Step {
    int x;
    int y;
};
// Straight ones first.
constexpr std::array<Step, 8> steps{{{1, 0}, {0, 1}, {-1, 0}, {0, -1}, {1, 1}, {-1, 1}, {-1, -1}, {1, -1}}};

// The least that a way can cost, as no cell costs less than 1.
double leastCost(Cell from, Cell to, bool diagonal) {
    const double x = std::abs(static_cast<double>(from.x) - to.x);
    const double y = std::abs(static_cast<double>(from.y) - to.y);
    return diagonal ? std::max(x, y) + (diagonalCost - 1.0) * std::min(x, y) : x + y;
}

double squaredDistance(Cell from, Cell to) {
    const double x = static_cast<double>(from.x) - to.x;
    const double y = static_cast<double>(from.y) - to.y;
    return x * x + y * y;
}

int sign(int value) { return (value > 0) - (value < 0); }

// What a search knows about the cells. Each thread keeps one, and a cell counts only if it has the number of this search,
// so that nothing needs to be cleared.
struct Notes {
    struct Note {
        double cost = 0.0;
        std::uint32_t search = 0;
        std::uint8_t step = 0;  // that led here
        bool done = false;
    };
    std::vector<Note> notes;
    std::uint32_t search = 0;

    void begin(std::size_t cells) {
        if (notes.size() < cells) {
            notes.resize(cells);
        }
        if (++search == 0) {
            std::ranges::fill(notes, Note{});
            search = 1;
        }
    }
};

struct Open {
    double estimate = 0.0;
    double cost = 0.0;
    std::size_t index = 0;
};
// Of equal ones, the one that has come further is first, and then the one with the lower index. Two searches never differ.
struct Later {
    bool operator()(const Open& a, const Open& b) const {
        if (a.estimate != b.estimate) {
            return a.estimate > b.estimate;
        }
        return a.cost != b.cost ? a.cost < b.cost : a.index > b.index;
    }
};

}  // namespace

NavMap::NavMap(const CellArea& area) : area_(area) {
    const auto count = static_cast<std::size_t>(area.count());
    costs_.resize(count);
    free_.resize(count);
}

std::size_t NavMap::indexOf(Cell cell) const {
    return static_cast<std::size_t>((std::int64_t{cell.y} - area_->low.y) * area_->width() + (cell.x - area_->low.x));
}

Cell NavMap::cellAt(std::size_t index) const {
    const auto width = static_cast<std::size_t>(area_->width());
    return {area_->low.x + static_cast<std::int32_t>(index % width), area_->low.y + static_cast<std::int32_t>(index / width)};
}

float NavMap::cost(Cell cell) const { return area_ && area_->contains(cell) ? costs_[indexOf(cell)] : 0.0f; }

void NavMap::setCost(Cell cell, float cost) { costs_[indexOf(cell)] = cost; }

void NavMap::updateFreeSquares(const CellArea& changed) {
    // A square that starts further away than its largest size cannot reach the change.
    const Cell low{std::max(area_->low.x, changed.low.x - mostSize), std::max(area_->low.y, changed.low.y - mostSize)};
    const auto at = [&](std::int32_t x, std::int32_t y) -> int {
        return x > area_->high.x || y > area_->high.y ? 0 : free_[indexOf({x, y})];
    };
    for (std::int32_t y = changed.high.y; y >= low.y; --y) {
        for (std::int32_t x = changed.high.x; x >= low.x; --x) {
            const std::size_t index = indexOf({x, y});
            free_[index] = costs_[index] <= 0.0f
                               ? std::uint8_t{0}
                               : static_cast<std::uint8_t>(std::min(
                                     mostSize, 1 + std::min({at(x + 1, y), at(x, y + 1), at(x + 1, y + 1)})));
        }
    }
}

bool NavMap::fits(Cell cell, int size) const {
    return area_ && area_->contains(cell) && free_[indexOf(cell)] >= size;
}

float NavMap::costOf(Cell cell, int size) const {
    float highest = 0.0f;
    for (int y = 0; y < size; ++y) {
        const auto row = costs_.begin() + static_cast<std::ptrdiff_t>(indexOf({cell.x, cell.y + y}));
        highest = std::max(highest, *std::max_element(row, row + size));
    }
    return highest;
}

Cell NavMap::cellUnder(Vec2 position, int size) {
    // Far away from every map if it is beyond the limit.
    const auto whole = [&](float value) {
        constexpr double limit = 1e9;
        const double low = std::floor(static_cast<double>(value) - (size - 1) * 0.5);
        return static_cast<std::int32_t>(low >= -limit ? std::min(low, limit) : -limit);
    };
    return {whole(position.x), whole(position.y)};
}

std::optional<Cell> NavMap::freeCellNear(Vec2 position, int size) const {
    const Cell middle = cellUnder(position, size);
    const double x = position.x - (size - 1) * 0.5;
    const double y = position.y - (size - 1) * 0.5;
    if (fits(middle, size)) {
        return middle;
    }
    std::optional<Cell> nearest;
    double distance = 0.0;
    for (int row = -2; row <= 2; ++row) {
        for (int column = -2; column <= 2; ++column) {
            const Cell cell{middle.x + column, middle.y + row};
            const double offsetX = cell.x + 0.5 - x;
            const double offsetY = cell.y + 0.5 - y;
            const double found = offsetX * offsetX + offsetY * offsetY;
            if (fits(cell, size) && (!nearest || found < distance)) {
                nearest = cell;
                distance = found;
            }
        }
    }
    return nearest;
}

bool NavMap::canStep(Cell from, int x, int y, int size) const {
    return fits({from.x + x, from.y + y}, size) &&
           (x == 0 || y == 0 || (fits({from.x + x, from.y}, size) && fits({from.x, from.y + y}, size)));
}

std::optional<CellPath> NavMap::findPath(Cell from, Cell to, const SearchOptions& options,
                                         const std::function<bool()>& cancelled) const {
    if (!fits(from, options.size) || (!options.nearest && !fits(to, options.size))) {
        return std::nullopt;
    }
    thread_local Notes notes;
    notes.begin(costs_.size());
    std::priority_queue<Open, std::vector<Open>, Later> open;
    const std::size_t start = indexOf(from);
    const std::size_t stepCount = options.diagonal ? steps.size() : steps.size() / 2;
    notes.notes[start] = {.search = notes.search};
    open.push({leastCost(from, to, options.diagonal), 0.0, start});

    std::optional<std::size_t> end;
    double endDistance = 0.0;
    double endCost = 0.0;
    int count = 0;
    while (!open.empty()) {
        const Open next = open.top();
        open.pop();
        Notes::Note& note = notes.notes[next.index];
        if (note.done) {
            continue;
        }
        note.done = true;
        if (cancelled && ++count % 1024 == 0 && cancelled()) {
            return std::nullopt;
        }
        const Cell cell = cellAt(next.index);
        if (cell == to) {
            end = next.index;
            break;
        }
        if (options.nearest) {
            const double distance = squaredDistance(cell, to);
            if (!end || distance < endDistance ||
                (distance == endDistance &&
                 (next.cost < endCost || (next.cost == endCost && next.index < *end)))) {
                end = next.index;
                endDistance = distance;
                endCost = next.cost;
            }
        }
        for (std::size_t i = 0; i < stepCount; ++i) {
            const Step step = steps[i];
            if (!canStep(cell, step.x, step.y, options.size)) {
                continue;
            }
            const Cell neighbour{cell.x + step.x, cell.y + step.y};
            const double cost = next.cost + costOf(neighbour, options.size) * (i < 4 ? 1.0 : diagonalCost);
            const double estimate = cost + leastCost(neighbour, to, options.diagonal);
            // With nearest, a cell on the way to an unreachable target can still be the end.
            if (options.maxCost && (options.nearest ? cost : estimate) > *options.maxCost) {
                continue;
            }
            const std::size_t index = indexOf(neighbour);
            Notes::Note& known = notes.notes[index];
            if (known.search == notes.search && (known.done || known.cost <= cost)) {
                continue;
            }
            known = {.cost = cost, .search = notes.search, .step = static_cast<std::uint8_t>(i)};
            open.push({estimate, cost, index});
        }
    }
    if (!end) {
        return std::nullopt;
    }

    CellPath path;
    path.cost = notes.notes[*end].cost;
    Cell cell = cellAt(*end);
    path.complete = cell == to;
    path.cells.push_back(cell);
    std::optional<std::uint8_t> direction;
    while (cell != from) {
        const std::uint8_t step = notes.notes[indexOf(cell)].step;
        if (direction && *direction != step) {
            path.cells.push_back(cell);
        }
        direction = step;
        cell = {cell.x - steps[step].x, cell.y - steps[step].y};
    }
    if (direction) {
        path.cells.push_back(cell);
    }
    std::ranges::reverse(path.cells);
    return path;
}

bool NavMap::isClear(Cell from, Cell to, int size) const {
    if (!fits(from, size)) {
        return false;
    }
    // A path consists of straight and diagonal lines. Any other line follows the cells nearest to it.
    const std::int64_t width = std::abs(std::int64_t{to.x} - from.x);
    const std::int64_t height = std::abs(std::int64_t{to.y} - from.y);
    std::int64_t balance = width - height;
    while (from != to) {
        const std::int64_t twice = 2 * balance;
        const int x = twice > -height ? sign(to.x - from.x) : 0;
        const int y = twice < width ? sign(to.y - from.y) : 0;
        if (!canStep(from, x, y, size)) {
            return false;
        }
        balance += (x != 0 ? -height : 0) + (y != 0 ? width : 0);
        from = {from.x + x, from.y + y};
    }
    return true;
}

}  // namespace mutt::bloodhound
