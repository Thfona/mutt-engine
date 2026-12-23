#include "outlines.h"

#include <algorithm>
#include <cmath>

namespace mutt::dachshund {
namespace {

constexpr std::int64_t unit = TileShape::unit;
constexpr int size = Tilemap::chunkSize;

TilePoint operator+(TilePoint a, TilePoint b) { return {a.x + b.x, a.y + b.y}; }
TilePoint operator-(TilePoint a, TilePoint b) { return {a.x - b.x, a.y - b.y}; }
// Tiles are small, so directions within one cell cannot overflow.
std::int64_t cross(TilePoint a, TilePoint b) { return a.x * b.y - a.y * b.x; }
std::int64_t dot(TilePoint a, TilePoint b) { return a.x * b.x + a.y * b.y; }

struct Edge {
    TilePoint from;
    TilePoint to;
    bool own = false;  // belongs to a cell of the chunk
    int next = -1;
    int previous = -1;
    bool used = false;
};

// Counterclockwise around the cell: bottom to the right, right side up, top to the left, left side down.
std::array<TilePoint, 2> edgeOnSide(std::size_t side, std::int64_t low, std::int64_t high) {
    switch (side) {
        case 0: return {TilePoint{low, 0}, TilePoint{high, 0}};
        case 1: return {TilePoint{unit, low}, TilePoint{unit, high}};
        case 2: return {TilePoint{high, unit}, TilePoint{low, unit}};
        default: return {TilePoint{0, high}, TilePoint{0, low}};
    }
}

constexpr std::array<Cell, 4> neighbours{{{0, -1}, {1, 0}, {0, 1}, {-1, 0}}};

}  // namespace

TileShape::TileShape(const std::vector<TilePoint>& points) {
    for (std::size_t i = 0; i < points.size(); ++i) {
        const TilePoint a = points[i];
        const TilePoint b = points[(i + 1) % points.size()];
        const auto onSide = [&](std::size_t side, std::int64_t first, std::int64_t second) {
            Side& known = sides_[side];
            const std::int64_t low = std::min(first, second);
            const std::int64_t high = std::max(first, second);
            // Points on a straight line can split a side into several edges.
            known = known.low == known.high ? Side{low, high} : Side{std::min(known.low, low), std::max(known.high, high)};
        };
        if (a == b) {
            continue;
        }
        if (a.y == 0 && b.y == 0) {
            onSide(0, a.x, b.x);
        } else if (a.x == unit && b.x == unit) {
            onSide(1, a.y, b.y);
        } else if (a.y == unit && b.y == unit) {
            onSide(2, a.x, b.x);
        } else if (a.x == 0 && b.x == 0) {
            onSide(3, a.y, b.y);
        } else {
            inner_.push_back({a, b});
        }
    }
}

void Outlines::touch(Cell cell) {
    // Corners join edges of up to four cells, so the cells around this one are concerned as well.
    for (const int y : {-1, 1}) {
        for (const int x : {-1, 1}) {
            changed_.insert({(cell.x + x) >> 5, (cell.y + y) >> 5});
        }
    }
}

void Outlines::clear() {
    chunks_.clear();
    changed_.clear();
}

void Outlines::renew() {
    ++version_;
    for (auto& [position, chunk] : chunks_) {
        chunk.version = version_;
    }
}

void Outlines::update(const Lookup& lookup, basenji::JobSystem& jobs) {
    if (changed_.empty()) {
        return;
    }
    const std::vector<Cell> positions(changed_.begin(), changed_.end());
    changed_.clear();
    std::vector<std::vector<Line>> results(positions.size());
    constexpr std::size_t together = 16;  // a job for less would cost more than it saves
    std::vector<basenji::Job<void>> waiting;
    for (std::size_t begin = together; begin < positions.size(); begin += together) {
        waiting.push_back(jobs.submit(basenji::Priority::High, [&, begin](basenji::JobContext&) -> Result<void> {
            for (std::size_t i = begin; i < std::min(begin + together, positions.size()); ++i) {
                results[i] = trace(positions[i], lookup);
            }
            return {};
        }));
    }
    for (std::size_t i = 0; i < std::min(together, positions.size()); ++i) {
        results[i] = trace(positions[i], lookup);
    }
    for (basenji::Job<void>& job : waiting) {
        [[maybe_unused]] const Result<void> done = job.wait();
    }
    ++version_;
    for (std::size_t i = 0; i < positions.size(); ++i) {
        if (results[i].empty()) {
            chunks_.erase(positions[i]);
        } else {
            chunks_[positions[i]] = {std::move(results[i]), version_};
        }
    }
}

std::vector<Outlines::Line> Outlines::trace(Cell chunk, const Lookup& lookup) {
    // The cells of the chunk and one more on each side.
    constexpr int width = size + 2;
    std::array<const TileShape*, std::size_t{width} * width> shapes{};
    const auto at = [&](int x, int y) -> const TileShape* {
        return x < 0 || y < 0 || x >= width || y >= width ? nullptr : shapes[static_cast<std::size_t>(y * width + x)];
    };
    bool any = false;
    for (int y = 0; y < width; ++y) {
        for (int x = 0; x < width; ++x) {
            const TileShape* shape = lookup({chunk.x * size + x - 1, chunk.y * size + y - 1});
            shapes[static_cast<std::size_t>(y * width + x)] = shape;
            any = any || (shape && x > 0 && y > 0 && x <= size && y <= size);
        }
    }
    if (!any) {
        return {};
    }

    // Solid areas that share a part of a side have no edge there.
    std::vector<Edge> edges;
    for (int y = 0; y < width; ++y) {
        for (int x = 0; x < width; ++x) {
            const TileShape* shape = at(x, y);
            if (!shape) {
                continue;
            }
            const TilePoint corner{(std::int64_t{chunk.x} * size + x - 1) * unit, (std::int64_t{chunk.y} * size + y - 1) * unit};
            const bool own = x > 0 && y > 0 && x <= size && y <= size;
            const auto add = [&](const std::array<TilePoint, 2>& edge) {
                edges.push_back({.from = corner + edge[0], .to = corner + edge[1], .own = own});
            };
            for (std::size_t side = 0; side < 4; ++side) {
                const TileShape::Side mine = shape->sides()[side];
                if (mine.low == mine.high) {
                    continue;
                }
                const TileShape* other = at(x + neighbours[side].x, y + neighbours[side].y);
                const TileShape::Side theirs = other ? other->sides()[(side + 2) % 4] : TileShape::Side{};
                const std::int64_t low = std::max(mine.low, theirs.low);
                const std::int64_t high = std::min(mine.high, theirs.high);
                if (low >= high) {
                    add(edgeOnSide(side, mine.low, mine.high));
                    continue;
                }
                if (mine.low < low) {
                    add(edgeOnSide(side, mine.low, low));
                }
                if (high < mine.high) {
                    add(edgeOnSide(side, high, mine.high));
                }
            }
            for (const auto& edge : shape->inner()) {
                add(edge);
            }
        }
    }

    // As many edges leave a point as lead to it.
    std::vector<int> byStart(edges.size());
    for (std::size_t i = 0; i < edges.size(); ++i) {
        byStart[i] = static_cast<int>(i);
    }
    const auto startOf = [&](int index) { return edges[static_cast<std::size_t>(index)].from; };
    std::ranges::stable_sort(byStart, {}, startOf);
    for (std::size_t i = 0; i < edges.size(); ++i) {
        const auto leaving = std::ranges::equal_range(byStart, edges[i].to, {}, startOf);
        // Where only corners touch, turning left as far as possible stays at the same solid area.
        const TilePoint direction = edges[i].to - edges[i].from;
        double best = 0.0;
        for (const int candidate : leaving) {
            const Edge& other = edges[static_cast<std::size_t>(candidate)];
            const TilePoint turn = other.to - other.from;
            const double angle =
                std::atan2(static_cast<double>(cross(direction, turn)), static_cast<double>(dot(direction, turn)));
            if (edges[i].next < 0 || angle > best) {
                edges[i].next = candidate;
                best = angle;
            }
        }
        if (edges[i].next >= 0) {
            edges[static_cast<std::size_t>(edges[i].next)].previous = static_cast<int>(i);
        }
    }

    const auto isOwn = [&](int index) { return index >= 0 && edges[static_cast<std::size_t>(index)].own; };
    // Leaves out points where the outline goes straight on.
    const auto isStraight = [](TilePoint a, TilePoint b, TilePoint c) { return cross(b - a, c - b) == 0; };
    std::vector<Line> lines;
    const auto follow = [&](std::size_t start) {
        const auto edge = [&](int index) -> const Edge& { return edges[static_cast<std::size_t>(index)]; };
        const int previous = edges[start].previous;
        const bool open = !isOwn(previous);
        std::vector<TilePoint> points;
        if (open) {
            // Without a neighbour, the line goes straight on.
            points.push_back(previous >= 0 ? edge(previous).from
                                           : edges[start].from + edges[start].from - edges[start].to);
        }
        const std::size_t first = points.size();
        points.push_back(edges[start].from);
        std::size_t current = start;
        while (true) {
            edges[current].used = true;
            const TilePoint to = edges[current].to;
            if (points.size() >= first + 2 && isStraight(points[points.size() - 2], points.back(), to)) {
                points.back() = to;
            } else {
                points.push_back(to);
            }
            const int next = edges[current].next;
            if (!isOwn(next) || edge(next).used) {
                break;
            }
            current = static_cast<std::size_t>(next);
        }
        if (open) {
            const int next = edges[current].next;
            points.push_back(next >= 0 ? edge(next).to
                                       : edges[current].to + edges[current].to - edges[current].from);
        } else {
            points.pop_back();  // the same as the first
            if (points.size() > 3 && isStraight(points.back(), points[0], points[1])) {
                points.erase(points.begin());
            }
        }
        lines.push_back({std::move(points), !open});
    };
    for (std::size_t i = 0; i < edges.size(); ++i) {
        if (edges[i].own && !edges[i].used && !isOwn(edges[i].previous)) {
            follow(i);
        }
    }
    for (std::size_t i = 0; i < edges.size(); ++i) {
        if (edges[i].own && !edges[i].used) {
            follow(i);
        }
    }
    return lines;
}

}  // namespace mutt::dachshund
