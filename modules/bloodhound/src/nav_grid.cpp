#include "mutt/bloodhound/nav_grid.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <unordered_map>
#include <utility>

#include "mutt/bloodhound/nav_service.h"
#include "mutt/corgi/game_object.h"
#include "mutt/corgi/world.h"

namespace mutt::bloodhound {
namespace {

using dachshund::Tile;
using dachshund::Tilemap;
constexpr int chunkSize = Tilemap::chunkSize;

void collect(const corgi::GameObject& object, std::vector<Tilemap*>& found) {
    if (!object.activeInHierarchy()) {
        return;
    }
    for (Tilemap* tilemap : object.getComponents<Tilemap>()) {
        if (tilemap->enabled() && !tilemap->isDestroyed()) {
            found.push_back(tilemap);
        }
    }
    for (const auto& child : object.children()) {
        collect(*child, found);
    }
}

CellArea areaOfChunk(Cell chunk, Cell offset) {
    const Cell low{chunk.x * chunkSize + offset.x, chunk.y * chunkSize + offset.y};
    return {low, {low.x + chunkSize - 1, low.y + chunkSize - 1}};
}

// The part that both have.
std::optional<CellArea> overlap(const CellArea& a, const CellArea& b) {
    const CellArea both{{std::max(a.low.x, b.low.x), std::max(a.low.y, b.low.y)},
                        {std::min(a.high.x, b.high.x), std::min(a.high.y, b.high.y)}};
    return both.low.x <= both.high.x && both.low.y <= both.high.y ? std::optional(both) : std::nullopt;
}

// The cost of the tiles of a tilemap. Negative for solid ones.
class TileCosts {
public:
    TileCosts(const Tilemap& tilemap, const std::string& property) : tilemap_(tilemap), property_(property) {}

    float of(int number) {
        const auto [it, isNew] = known_.try_emplace(number, 1.0f);
        if (isNew && tilemap_.tileset()) {
            const Tile& tile = tilemap_.tileset()->tile(number);
            if (!tile.oneWay && (tilemap_.isSolid() || tile.collision != Tile::Collision::None)) {
                it->second = -1.0f;
            } else if (const auto cost = tile.properties.find(property_); cost != tile.properties.end()) {
                it->second = std::max(1.0f, static_cast<float>(cost->second.number()));
            }
        }
        return it->second;
    }

private:
    const Tilemap& tilemap_;
    const std::string& property_;
    std::unordered_map<int, float> known_;
};

Result<void> checkOptions(const FindPathOptions& options) {
    if (options.size < 1 || options.size > NavMap::mostSize) {
        return Error(ErrorCode::InvalidArgument, std::format("size must be from 1 to {}", NavMap::mostSize));
    }
    if (options.maxCost && !(*options.maxCost >= 0.0f)) {
        return Error(ErrorCode::InvalidArgument, "maxCost cannot be negative");
    }
    return {};
}

}  // namespace

void NavGrid::setCostProperty(std::string name) {
    if (name != costProperty_) {
        costProperty_ = std::move(name);
        isStale_ = true;
    }
}

// --- Following the tiles -----------------------------------------------------------------------------------------

Result<void> NavGrid::findLayers(Found& found) const {
    found.layers.clear();
    found.tilemaps.clear();
    collect(gameObject(), found.tilemaps);
    if (found.tilemaps.empty()) {
        return Error(ErrorCode::NotFound, "a NavGrid needs a Tilemap on its object or below it");
    }
    for (const Tilemap* tilemap : found.tilemaps) {
        const Affine2 matrix = tilemap->transform().worldMatrix();
        const Vec2 size{matrix.xAxis.x * tilemap->usedCellSize().x, matrix.yAxis.y * tilemap->usedCellSize().y};
        constexpr float rounding = 1e-4f;
        if (std::abs(matrix.xAxis.y) > rounding || std::abs(matrix.yAxis.x) > rounding || !(size.x > 0 && size.y > 0)) {
            return Error(ErrorCode::Unsupported,
                         std::format("the tilemap {} is turned or mirrored, which a NavGrid cannot follow",
                                     tilemap->gameObject().name()));
        }
        if (found.layers.empty()) {
            found.frame = {matrix.translation, size};
        }
        const Vec2 cells = found.frame.toCells(matrix.translation);
        const Vec2 whole{std::round(cells.x), std::round(cells.y)};
        const auto isNear = [](float a, float b) { return std::abs(a - b) <= 0.01f * std::max(1.0f, std::abs(b)); };
        if (!isNear(size.x, found.frame.cell.x) || !isNear(size.y, found.frame.cell.y) ||
            std::abs(cells.x - whole.x) > 0.01f || std::abs(cells.y - whole.y) > 0.01f || !(length(whole) < 1e6f)) {
            return Error(ErrorCode::Unsupported,
                         std::format("the tilemaps {} and {} do not have the same grid",
                                     found.tilemaps.front()->gameObject().name(), tilemap->gameObject().name()));
        }
        found.layers.push_back({.tilemap = tilemap->handle(),
                                .offset = {static_cast<std::int32_t>(whole.x), static_cast<std::int32_t>(whole.y)},
                                .revision = tilemap->revision()});
    }
    return {};
}

std::string NavGrid::problem() const {
    Found found;
    if (const auto result = findLayers(found); !result) {
        return result.error().text();
    }
    const auto area = areaOf(found);
    return area ? std::string() : area.error().text();
}

void NavGrid::noteChange(const CellArea& cells) {
    const Vec2 low = frame_.toWorld({static_cast<float>(cells.low.x), static_cast<float>(cells.low.y)});
    const Vec2 high = frame_.toWorld({static_cast<float>(cells.high.x) + 1.0f, static_cast<float>(cells.high.y) + 1.0f});
    if (!change_) {
        change_ = Rect{low.x, low.y, high.x - low.x, high.y - low.y};
        return;
    }
    const Vec2 first{std::min(low.x, change_->min().x), std::min(low.y, change_->min().y)};
    const Vec2 last{std::max(high.x, change_->max().x), std::max(high.y, change_->max().y)};
    change_ = Rect{first.x, first.y, last.x - first.x, last.y - first.y};
}

std::optional<Rect> NavGrid::takeChange() { return std::exchange(change_, std::nullopt); }

Result<void> NavGrid::update() {
    Found& found = found_;
    const auto forget = [&] {
        if (isKnown_ && map_->area()) {
            noteChange(*map_->area());
        }
        map_ = std::make_shared<NavMap>();
        isKnown_ = isShared_ = false;
        layers_.clear();
    };
    if (auto result = findLayers(found); !result) {
        forget();
        return result;
    }

    // The chunks that are different, if that is all.
    std::vector<CellArea> changed;
    bool isWhole = !isKnown_ || isStale_ || !std::ranges::equal(found.layers, layers_, &Layer::sameAs);
    for (std::size_t i = 0; i < found.layers.size() && !isWhole; ++i) {
        const auto chunks = found.tilemaps[i]->chunksChangedSince(layers_[i].revision);
        if (!chunks) {
            isWhole = true;
            break;
        }
        for (const Cell chunk : *chunks) {
            changed.push_back(areaOfChunk(chunk, found.layers[i].offset));
            const auto& area = map_->area();
            isWhole = isWhole || !area || !area->contains(changed.back().low) || !area->contains(changed.back().high);
        }
    }
    if (isWhole) {
        auto area = areaOf(found);
        if (!area) {
            forget();
            return std::move(area).error();
        }
        rebuild(found, *area);
        return {};
    }
    frame_ = found.frame;
    layers_ = found.layers;
    if (changed.empty()) {
        return {};
    }
    // Another tile often means nothing for a path, so the copy is only made if it does.
    std::optional<CellArea> difference;
    std::shared_ptr<NavMap> next = isShared_ ? std::make_shared<NavMap>(*map_) : map_;
    for (const CellArea& area : changed) {
        if (const auto cells = refill(*next, found, area)) {
            next->updateFreeSquares(*cells);
            difference = difference ? difference->including(*cells) : *cells;
        }
    }
    if (difference) {
        isShared_ = isShared_ && next == map_;
        map_ = std::move(next);
        noteChange(*difference);
    }
    return {};
}

Result<std::optional<CellArea>> NavGrid::areaOf(const Found& found) {
    // About 80 MB of memory, and 268 MB more for each thread that searches. A single tile that was painted far away by
    // mistake can make the area this large.
    constexpr std::int64_t mostCells = std::int64_t{4096} * 4096;
    std::optional<CellArea> area;
    for (std::size_t i = 0; i < found.layers.size(); ++i) {
        for (const Cell chunk : found.tilemaps[i]->chunks()) {
            const CellArea cells = areaOfChunk(chunk, found.layers[i].offset);
            area = area ? area->including(cells) : cells;
        }
        const std::int64_t width = area ? std::int64_t{area->high.x} - area->low.x + 1 : 0;
        const std::int64_t height = area ? std::int64_t{area->high.y} - area->low.y + 1 : 0;
        if (width > mostCells || height > mostCells || width * height > mostCells) {
            return Error(ErrorCode::Unsupported,
                         std::format("with the tilemap {}, the NavGrid covers {} by {} cells, which is more than the {} "
                                     "that are possible. A tile may be far away from the others",
                                     found.tilemaps[i]->gameObject().name(), width, height, mostCells));
        }
    }
    return area;
}

void NavGrid::rebuild(const Found& found, const std::optional<CellArea>& area) {
    auto next = area ? std::make_shared<NavMap>(*area) : std::make_shared<NavMap>();
    if (area) {
        refill(*next, found, *area);
        next->updateFreeSquares(*area);
    }
    // Cells can only be compared if they have the same numbers.
    const bool isSameGrid = !layers_.empty() && layers_.front().tilemap == found.layers.front().tilemap &&
                            frame_.cell == found.frame.cell;
    if (isKnown_ && !isSameGrid) {
        if (map_->area()) {
            noteChange(*map_->area());
        }
        frame_ = found.frame;
        if (area) {
            noteChange(*area);
        }
    } else if (isKnown_) {
        frame_ = found.frame;
        std::optional<CellArea> difference;
        for (const NavMap* map : {map_.get(), std::as_const(next).get()}) {
            if (!map->area()) {
                continue;
            }
            for (std::int32_t y = map->area()->low.y; y <= map->area()->high.y; ++y) {
                for (std::int32_t x = map->area()->low.x; x <= map->area()->high.x; ++x) {
                    const Cell cell{x, y};
                    if (map_->cost(cell) != next->cost(cell)) {
                        difference = difference ? difference->including({cell, cell}) : CellArea{cell, cell};
                    }
                }
            }
        }
        if (difference) {
            noteChange(*difference);
        }
    }
    frame_ = found.frame;
    layers_ = found.layers;
    map_ = std::move(next);
    isKnown_ = true;
    isShared_ = isStale_ = false;
}

std::optional<CellArea> NavGrid::refill(NavMap& map, const Found& found, const CellArea& area) const {
    const auto width = static_cast<std::size_t>(area.width());
    std::vector<float> costs(static_cast<std::size_t>(area.count()));
    std::array<int, chunkSize * chunkSize> tiles{};
    for (std::size_t i = 0; i < found.layers.size(); ++i) {
        const Cell offset = found.layers[i].offset;
        TileCosts tileCosts(*found.tilemaps[i], costProperty_);
        for (const Cell chunk : found.tilemaps[i]->chunks()) {
            const CellArea cells = areaOfChunk(chunk, offset);
            const auto both = overlap(cells, area);
            if (!both) {
                continue;
            }
            found.tilemaps[i]->readChunk(chunk, tiles);
            for (std::int32_t y = both->low.y; y <= both->high.y; ++y) {
                for (std::int32_t x = both->low.x; x <= both->high.x; ++x) {
                    const int tile = tiles[static_cast<std::size_t>((y - cells.low.y) * chunkSize + x - cells.low.x)];
                    float& cost = costs[static_cast<std::size_t>(y - area.low.y) * width +
                                        static_cast<std::size_t>(x - area.low.x)];
                    if (tile != Tilemap::empty && cost >= 0.0f) {
                        const float own = tileCosts.of(tile);
                        cost = own < 0.0f ? own : std::max(cost, own);
                    }
                }
            }
        }
    }
    std::optional<CellArea> difference;
    for (std::size_t i = 0; i < costs.size(); ++i) {
        const Cell cell{area.low.x + static_cast<std::int32_t>(i % width), area.low.y + static_cast<std::int32_t>(i / width)};
        const float cost = std::max(0.0f, costs[i]);
        if (map.cost(cell) != cost) {
            map.setCost(cell, cost);
            difference = difference ? difference->including({cell, cell}) : CellArea{cell, cell};
        }
    }
    return difference;
}

std::shared_ptr<const NavMap> NavGrid::share() {
    isShared_ = true;
    return map_;
}

// --- Lua ---------------------------------------------------------------------------------------------------------

Result<std::shared_ptr<PathRequest>> NavGrid::findPath(Vec2 from, Vec2 to, std::shared_ptr<collie::Callback> function,
                                                       const std::optional<FindPathOptions>& options) {
    const FindPathOptions used = options.value_or(FindPathOptions());
    MUTT_TRY(checkOptions(used));
    MUTT_TRY(update());
    return world().service<NavService>()->add(*this, {from, to, used, std::move(function), false});
}

Result<void> NavGrid::waitForPath(Vec2 from, Vec2 to, const std::optional<FindPathOptions>& options,
                                  std::shared_ptr<collie::Callback> function) {
    const FindPathOptions used = options.value_or(FindPathOptions());
    MUTT_TRY(checkOptions(used));
    MUTT_TRY(update());
    world().service<NavService>()->add(*this, {from, to, used, std::move(function), true});
    return {};
}

Result<bool> NavGrid::isPathClear(const NavPath& path, const std::optional<PathUnit>& options) {
    const int size = options.value_or(PathUnit()).size;
    MUTT_TRY(checkOptions({.size = size}));
    MUTT_TRY(update());
    std::optional<Cell> last;
    for (const Vec2 point : path.points) {
        const Cell cell = NavMap::cellUnder(frame_.toCells(point), size);
        if (!map_->isClear(last.value_or(cell), cell, size)) {
            return false;
        }
        last = cell;
    }
    return true;
}

Result<std::optional<float>> NavGrid::costAt(Vec2 position) {
    MUTT_TRY(update());
    const float cost = map_->cost(NavMap::cellUnder(frame_.toCells(position), 1));
    return cost > 0.0f ? std::optional(cost) : std::nullopt;
}

}  // namespace mutt::bloodhound
