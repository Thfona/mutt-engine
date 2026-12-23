#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <vector>

#include "mutt/basenji/jobs.h"
#include "mutt/dachshund/tilemap.h"

namespace mutt::dachshund {

// Exact positions, so that neighbours always agree on where their borders meet. A tile is `unit` wide and high.
struct TilePoint {
    std::int64_t x = 0;
    std::int64_t y = 0;
    friend auto operator<=>(const TilePoint&, const TilePoint&) = default;
};

// The solid area of a tile: convex, counterclockwise, and relative to the bottom left corner of its cell.
class TileShape {
public:
    static constexpr std::int64_t unit = 1 << 16;

    explicit TileShape(const std::vector<TilePoint>& points);

    // The part of a side of the cell that is solid. Sides are bottom, right, top, and left. Empty if low == high.
    struct Side {
        std::int64_t low = 0;
        std::int64_t high = 0;
    };
    const std::array<Side, 4>& sides() const { return sides_; }
    // Edges that are not on a side of the cell.
    const std::vector<std::array<TilePoint, 2>>& inner() const { return inner_; }

private:
    std::array<Side, 4> sides_{};
    std::vector<std::array<TilePoint, 2>> inner_;
};

// Merges solid tiles into outlines, so that there are no seams between them. Each chunk has the parts of the outlines that
// belong to its own cells, so a change only concerns the chunks around it. See docs/specs/dachshund.md §4.
class Outlines {
public:
    // With the solid side on the left. If it is not closed, the first and the last point belong to the neighbouring parts.
    struct Line {
        std::vector<TilePoint> points;
        bool closed = false;
    };
    // The shape of the tile in a cell, or nullptr. Called on several threads at once.
    using Lookup = std::function<const TileShape*(Cell)>;
    struct Chunk {
        std::vector<Line> lines;
        std::uint32_t version = 0;
    };

    // Something in the cell changed, which can also concern the chunks next to it.
    void touch(Cell cell);
    void touchChunk(Cell chunk) { changed_.insert(chunk); }
    void clear();
    // All parts have to be used again, although they are the same.
    void renew();
    // Recalculates only what changed. Many chunks are shared among the workers, while this waits for them.
    void update(const Lookup& lookup, basenji::JobSystem& jobs);

    // Only chunks with at least one line.
    const std::map<Cell, Chunk>& chunks() const { return chunks_; }

private:
    static std::vector<Line> trace(Cell chunk, const Lookup& lookup);

    std::map<Cell, Chunk> chunks_;
    std::set<Cell> changed_;
    std::uint32_t version_ = 0;
};

}  // namespace mutt::dachshund
