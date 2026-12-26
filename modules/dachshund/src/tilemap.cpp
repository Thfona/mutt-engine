#include "mutt/dachshund/tilemap.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <format>
#include <iterator>
#include <limits>
#include <set>
#include <utility>

#include "mutt/beagle/log.h"
#include "mutt/corgi/game_object.h"
#include "mutt/corgi/world.h"
#include "mutt/dalmatian/rendering_service.h"
#include "outlines.h"

namespace mutt::dachshund {
namespace {

Error invalid(std::string text) { return Error(ErrorCode::InvalidData, std::move(text)); }

// A tile and its orientation in one number, which is negative for an empty cell.
constexpr int orientationShift = 24;
static_assert(Tileset::mostTiles == 1 << orientationShift);
constexpr int numberOf(std::int32_t code) { return code < 0 ? Tilemap::empty : code & (Tileset::mostTiles - 1); }
// From 0 to 7: whether it is mirrored, and twice the number of quarter turns.
constexpr std::size_t orientationOf(std::int32_t code) {
    return code < 0 ? 0 : static_cast<std::size_t>(code >> orientationShift);
}
constexpr bool liesAcross(std::int32_t code) { return (orientationOf(code) & 2) != 0; }
std::int32_t codeOf(const PlacedTile& tile) {
    return tile.number < 0 ? Tilemap::empty
                           : tile.number | ((tile.orientation.flipX ? 1 : 0) + tile.orientation.rotation / 90 * 2)
                                               << orientationShift;
}
PlacedTile placedOf(std::int32_t code) {
    const auto orientation = static_cast<int>(orientationOf(code));
    return {numberOf(code), {(orientation & 1) != 0, orientation / 2 * 90}};
}

// The corners of a shape, in the same direction.
std::vector<TilePoint> oriented(std::vector<TilePoint> points, std::size_t orientation) {
    constexpr std::int64_t unit = TileShape::unit;
    if ((orientation & 1) != 0) {
        for (TilePoint& point : points) {
            point.x = unit - point.x;
        }
        std::ranges::reverse(points);
    }
    for (std::size_t turn = 0; turn < orientation / 2; ++turn) {
        for (TilePoint& point : points) {
            point = {unit - point.y, point.x};
        }
    }
    return points;
}

// Turns a sprite within its rectangle.
void turn(dalmatian::SpriteInstance& sprite, std::size_t quarters) {
    for (std::size_t i = 0; i < quarters; ++i) {
        sprite.position += sprite.xAxis;
        sprite.xAxis = std::exchange(sprite.yAxis, -sprite.xAxis);
    }
}

std::optional<Cell> readChunkName(std::string_view name) {
    Cell cell;
    const char* const last = name.data() + name.size();
    const auto [comma, code] = std::from_chars(name.data(), last, cell.x);
    if (code != std::errc() || comma == last || *comma != ',') {
        return std::nullopt;
    }
    const auto [end, secondCode] = std::from_chars(comma + 1, last, cell.y);
    // Every cell of the chunk must have a number.
    constexpr int limit = std::numeric_limits<std::int32_t>::max() / Tilemap::chunkSize - 1;
    if (secondCode != std::errc() || end != last || std::abs(std::int64_t{cell.x}) > limit ||
        std::abs(std::int64_t{cell.y}) > limit) {
        return std::nullopt;
    }
    return cell;
}

// Reads what writeTiles writes. The error does not say which chunk it is about.
Result<void> readTiles(std::string_view text, std::span<std::int32_t> tiles) {
    const auto readNumber = [](std::string_view& rest) -> std::optional<std::int32_t> {
        std::int32_t number = 0;
        const auto [end, code] = std::from_chars(rest.data(), rest.data() + rest.size(), number);
        if (code != std::errc()) {
            return std::nullopt;
        }
        rest.remove_prefix(static_cast<std::size_t>(end - rest.data()));
        return number;
    };
    std::size_t filled = 0;
    while (!text.empty()) {
        const std::string_view item = text.substr(0, text.find(' '));
        std::string_view rest = item;
        std::optional<std::int32_t> tile = readNumber(rest);
        std::int32_t count = 1;
        if (tile && rest.starts_with('x')) {
            count = *tile;
            rest.remove_prefix(1);
            tile = readNumber(rest);
        }
        TileOrientation orientation;
        if (tile && *tile >= 0 && rest.starts_with('f')) {
            orientation.flipX = true;
            rest.remove_prefix(1);
        }
        if (tile && *tile >= 0 && rest.starts_with('r')) {
            rest.remove_prefix(1);
            orientation.rotation = readNumber(rest).value_or(0);
            if (orientation.rotation != 90 && orientation.rotation != 180 && orientation.rotation != 270) {
                tile.reset();
            }
        }
        if (!tile || !rest.empty() || *tile < Tilemap::empty || *tile >= Tileset::mostTiles || count < 1) {
            return invalid(std::format(
                "\"{}\" is not the number of a tile, a turned one such as \"7fr90\", or a group of them such as \"4x7\"",
                item));
        }
        if (static_cast<std::size_t>(count) > tiles.size() - filled) {
            return invalid(std::format("there are more than {} tiles", tiles.size()));
        }
        std::ranges::fill(tiles.subspan(filled, static_cast<std::size_t>(count)), codeOf({*tile, orientation}));
        filled += static_cast<std::size_t>(count);
        text.remove_prefix(std::min(text.size(), item.size() + 1));
    }
    if (filled != tiles.size()) {
        return invalid(std::format("there are {} tiles instead of {}", filled, tiles.size()));
    }
    return {};
}

// All numbers are the same kind, so that they can be compared.
collie::Var propertyValue(const collie::Value& value) {
    if (const bool* boolean = value.asBool()) {
        return *boolean;
    }
    if (const std::string* text = value.asString()) {
        return *text;
    }
    return value.number();
}

// Rows of one-way tiles come after all chunks.
constexpr std::uint64_t rowGroups = std::uint64_t{1} << 63;
std::uint64_t groupOfRow(std::int32_t row) {
    return rowGroups | static_cast<std::uint64_t>(std::int64_t{row} - std::numeric_limits<std::int32_t>::min());
}
std::int32_t rowOfGroup(std::uint64_t group) {
    return static_cast<std::int32_t>(static_cast<std::int64_t>(group & ~rowGroups) + std::numeric_limits<std::int32_t>::min());
}
std::uint64_t groupOf(Cell chunk) {
    // Offsets, so that the order is the same as that of the chunks and the first bit is free.
    const auto part = [](std::int32_t value) {
        return static_cast<std::uint64_t>(std::int64_t{value} + (std::int64_t{1} << 30));
    };
    return part(chunk.x) << 32 | part(chunk.y);
}
Cell chunkOfGroup(std::uint64_t group) {
    const auto part = [](std::uint64_t value) {
        return static_cast<std::int32_t>(static_cast<std::int64_t>(value & 0xFFFFFFFFu) - (std::int64_t{1} << 30));
    };
    return {part(group >> 32), part(group)};
}

}  // namespace

struct Tilemap::Solid {
    Outlines outlines;
    // The first is the whole cell. Others are there in all eight orientations.
    std::vector<TileShape> shapes;
    bool all = false;  // whether tiles without a shape are solid
    struct Place {
        std::uint32_t first = 0;
        bool isSolid = false;
        bool turns = false;
    };
    std::vector<Place> places;  // of the shapes, by tile number
    std::vector<bool> oneWay;   // by tile number
    struct Row {
        std::set<std::int32_t> columns;
        std::uint32_t version = 0;
    };
    std::map<std::int32_t, Row> oneWayRows;
    std::uint32_t version = 0;  // never repeats, also if a row comes back

    const TileShape* shapeOf(std::int32_t code) const {
        const auto index = static_cast<std::size_t>(numberOf(code));
        if (code < 0) {
            return nullptr;
        }
        if (index >= places.size() || !places[index].isSolid) {
            return all && !isOneWay(code) ? &shapes.front() : nullptr;
        }
        return &shapes[places[index].first + (places[index].turns ? orientationOf(code) : 0)];
    }
    bool isOneWay(std::int32_t code) const {
        const auto index = static_cast<std::size_t>(numberOf(code));
        return code >= 0 && index < oneWay.size() && oneWay[index];
    }
};

std::string writeTiles(std::span<const PlacedTile> tiles) {
    std::string text;
    for (std::size_t i = 0; i < tiles.size();) {
        std::size_t end = i + 1;
        while (end < tiles.size() && tiles[end] == tiles[i]) {
            ++end;
        }
        if (!text.empty()) {
            text += ' ';
        }
        if (end - i > 1) {
            text += std::to_string(end - i) + 'x';
        }
        text += std::to_string(tiles[i].number);
        if (tiles[i].orientation.flipX) {
            text += 'f';
        }
        if (tiles[i].orientation.rotation != 0) {
            text += 'r' + std::to_string(tiles[i].orientation.rotation);
        }
        i = end;
    }
    return text;
}

CellArea CellArea::between(Cell a, Cell b) {
    return {{std::min(a.x, b.x), std::min(a.y, b.y)}, {std::max(a.x, b.x), std::max(a.y, b.y)}};
}

CellArea CellArea::including(const CellArea& other) const {
    return {{std::min(low.x, other.low.x), std::min(low.y, other.low.y)},
            {std::max(high.x, other.high.x), std::max(high.y, other.high.y)}};
}

Tilemap::Tilemap() : solid_(std::make_unique<Solid>()) {}
Tilemap::~Tilemap() = default;

// The shift rounds down, so that negative cells work as well.
Cell Tilemap::chunkOf(Cell cell) { return {cell.x >> 5, cell.y >> 5}; }

std::size_t Tilemap::indexIn(Cell cell) {
    static_assert(chunkSize == 1 << 5);
    return static_cast<std::size_t>((cell.y & (chunkSize - 1)) * chunkSize + (cell.x & (chunkSize - 1)));
}

std::int32_t Tilemap::codeAt(Cell cell) const {
    const auto it = chunks_.find(chunkOf(cell));
    return it == chunks_.end() ? empty : it->second.tiles[indexIn(cell)];
}

void Tilemap::forgetSprites() {
    for (auto& [position, chunk] : chunks_) {
        chunk.drawn = false;
    }
}

void Tilemap::setTileset(labrador::AssetRef<Tileset> tileset) {
    tileset_ = std::move(tileset);
    usedVersion_ = tileset_.version();
    forgetSprites();
    collisionChanged();
}

void Tilemap::collisionChanged() {
    wholeRevision_ = ++revision_;
    chunkRevisions_.clear();
    solid_->outlines.clear();
    solid_->shapes.clear();
    solid_->places.clear();
    solid_->oneWay.clear();
    solid_->oneWayRows.clear();
    ++solid_->version;
    solid_->all = isSolid_ && tileset_;
    constexpr std::int64_t unit = TileShape::unit;
    solid_->shapes.emplace_back(std::vector<TilePoint>{{0, 0}, {unit, 0}, {unit, unit}, {0, unit}});
    if (tileset_) {
        const auto [width, height] = tileset_->tileSize();
        for (const Tileset::Part& part : tileset_->parts()) {
            for (const auto& [number, tile] : part.tileset().tiles()) {
                const std::int64_t global = std::int64_t{part.first} + number;
                if (global >= part.end) {
                    break;
                }
                const auto index = static_cast<std::size_t>(global);
                if (tile.oneWay) {
                    solid_->oneWay.resize(std::max(solid_->oneWay.size(), index + 1));
                    solid_->oneWay[index] = true;
                    continue;
                }
                if (tile.collision == Tile::Collision::None) {
                    continue;
                }
                solid_->places.resize(std::max(solid_->places.size(), index + 1));
                if (tile.collision == Tile::Collision::Full) {
                    solid_->places[index] = {0, true, false};
                    continue;
                }
                solid_->places[index] = {static_cast<std::uint32_t>(solid_->shapes.size()), true, true};
                float area = 0.0f;
                std::vector<TilePoint> points;
                for (std::size_t i = 0; i < tile.polygon.size(); ++i) {
                    const Vec2 point = tile.polygon[i];
                    area += cross(point, tile.polygon[(i + 1) % tile.polygon.size()]);
                    points.push_back({std::llround(static_cast<double>(point.x) / width * unit),
                                      std::llround(static_cast<double>(point.y) / height * unit)});
                }
                if (area < 0.0f) {
                    std::ranges::reverse(points);
                }
                for (std::size_t orientation = 0; orientation < 8; ++orientation) {
                    solid_->shapes.emplace_back(oriented(points, orientation));
                }
            }
        }
        bool isStretched = false;
        for (const auto& [position, chunk] : chunks_) {
            bool hasSolid = false;
            for (int i = 0; i < chunkSize * chunkSize; ++i) {
                const std::int32_t tile = chunk.tiles[static_cast<std::size_t>(i)];
                hasSolid = hasSolid || solid_->shapeOf(tile);
                isStretched = isStretched || (width != height && liesAcross(tile));
                if (solid_->isOneWay(tile)) {
                    Solid::Row& row = solid_->oneWayRows[position.y * chunkSize + i / chunkSize];
                    row.columns.insert(position.x * chunkSize + i % chunkSize);
                    row.version = solid_->version;
                }
            }
            if (hasSolid) {
                solid_->outlines.touchChunk(position);
            }
        }
        if (isStretched) {
            MUTT_LOG_ERROR("dachshund", "a tilemap has tiles of {} that are turned by 90 or 270 degrees, which only looks "
                                        "right if tiles are square", tileset_.path());
        }
    }
    shapesChanged();
}

void Tilemap::updateTileset() {
    if (usedVersion_ != tileset_.version()) {
        setTileset(tileset_);
    }
}

Result<void> Tilemap::setCellSize(std::optional<Vec2> size) {
    if (size && !(size->x > 0 && size->y > 0 && std::isfinite(size->x) && std::isfinite(size->y))) {
        return Error(ErrorCode::InvalidArgument, "the size of a cell must be greater than zero");
    }
    cellSize_ = size;
    solid_->outlines.renew();
    ++solid_->version;
    for (auto& [y, row] : solid_->oneWayRows) {
        row.version = solid_->version;
    }
    shapesChanged();
    return {};
}

std::shared_ptr<const collie::Value> Tilemap::cells() const {
    if (chunks_.empty()) {
        return nullptr;
    }
    collie::Object object;
    std::vector<PlacedTile> tiles(chunkSize * chunkSize);
    for (const auto& [position, chunk] : chunks_) {
        std::ranges::transform(chunk.tiles, tiles.begin(), placedOf);
        object.set(std::format("{},{}", position.x, position.y), writeTiles(tiles));
    }
    return std::make_shared<const collie::Value>(std::move(object));
}

Result<void> Tilemap::setCells(std::shared_ptr<const collie::Value> cells) {
    std::map<Cell, Chunk> chunks;
    if (cells && !cells->isNull()) {
        const collie::Object* object = cells->asObject();
        if (!object) {
            return invalid(std::format("cells must be an object, not {}", cells->typeName()));
        }
        for (const auto& [name, value] : *object) {
            const auto position = readChunkName(name);
            if (!position) {
                return invalid(std::format("\"{}\" in cells is not the position of a chunk, such as \"0,-1\"", name));
            }
            const std::string* text = value.asString();
            if (!text) {
                return invalid(std::format("the chunk \"{}\" must be text such as \"31x3 -1 992x7\"", name));
            }
            Chunk chunk;
            if (auto result = readTiles(*text, chunk.tiles); !result) {
                return std::move(result).error().withContext(std::format("the chunk \"{}\"", name));
            }
            chunk.used = static_cast<int>(std::ssize(chunk.tiles) - std::ranges::count(chunk.tiles, empty));
            if (chunk.used > 0) {
                chunks[*position] = std::move(chunk);
            }
        }
    }
    chunks_ = std::move(chunks);
    setTileset(tileset_);
    return {};
}

int Tilemap::getTile(int x, int y) const { return numberOf(codeAt({x, y})); }

PlacedTile Tilemap::placedTile(Cell cell) const { return placedOf(codeAt(cell)); }

std::optional<TileOrientation> Tilemap::getTileOrientation(int x, int y) const {
    const PlacedTile tile = placedTile({x, y});
    return tile.number == empty ? std::nullopt : std::optional(tile.orientation);
}

Result<void> Tilemap::checkTile(const PlacedTile& tile) const {
    const auto [number, orientation] = tile;
    const int rotation = orientation.rotation;
    if (rotation != 0 && rotation != 90 && rotation != 180 && rotation != 270) {
        return Error(ErrorCode::InvalidArgument, std::format("the rotation of a tile must be 0, 90, 180, or 270, not {}", rotation));
    }
    if (number == empty) {
        return {};
    }
    const auto count = tileset_ ? tileset_->tileCount() : std::nullopt;
    if (number < empty || number >= Tileset::mostTiles || (count && !tileset_->contains(number))) {
        if (count && number >= 0 && number < *count) {
            return Error(ErrorCode::InvalidArgument, std::format("there is no tile {} in the tileset", number));
        }
        return Error(ErrorCode::InvalidArgument,
                     count ? std::format("there is no tile {}. The tileset has {} tiles, and {} is an empty cell", number,
                                         *count, empty)
                           : std::format("{} is not the number of a tile", number));
    }
    if (rotation % 180 != 0 && tileset_ && tileset_->tileSize().width != tileset_->tileSize().height) {
        return Error(ErrorCode::InvalidArgument, "only square tiles can be turned by 90 or 270 degrees");
    }
    return {};
}

Result<void> Tilemap::setTile(int x, int y, int tile, const std::optional<TileOrientation>& orientation) {
    const CellTile cell{{x, y}, {tile, orientation.value_or(TileOrientation())}};
    return setTiles({&cell, 1});
}

Result<void> Tilemap::setTiles(std::span<const CellTile> cells) {
    for (const CellTile& cell : cells) {
        MUTT_TRY(checkTile(cell.tile));
    }
    restoreTiles(cells);
    return {};
}

void Tilemap::restoreTiles(std::span<const CellTile> cells) {
    for (const CellTile& cell : cells) {
        replace(cell.cell, codeOf(cell.tile));
    }
}

// Outlines are only marked here, and calculated once when the simulation or the editor asks for them.
void Tilemap::replace(Cell cell, std::int32_t code) {
    auto it = chunks_.find(chunkOf(cell));
    if (it == chunks_.end()) {
        if (code == empty) {
            return;
        }
        it = chunks_.try_emplace(chunkOf(cell)).first;
    }
    Chunk& chunk = it->second;
    std::int32_t& current = chunk.tiles[indexIn(cell)];
    if (current == code) {
        return;
    }
    const TileShape* before = solid_->shapeOf(current);
    const TileShape* after = solid_->shapeOf(code);
    const bool wasOneWay = solid_->isOneWay(current);
    const bool isOneWay = solid_->isOneWay(code);
    chunk.used += (code != empty ? 1 : 0) - (current != empty ? 1 : 0);
    current = code;
    chunk.drawn = false;
    chunkRevisions_[chunkOf(cell)] = ++revision_;
    if (chunk.used == 0) {
        chunks_.erase(it);
    }
    if (before != after) {
        solid_->outlines.touch(cell);
        shapesChanged();
    }
    if (wasOneWay != isOneWay) {
        Solid::Row& row = solid_->oneWayRows[cell.y];
        row.version = ++solid_->version;
        if (isOneWay) {
            row.columns.insert(cell.x);
        } else if (row.columns.erase(cell.x); row.columns.empty()) {
            solid_->oneWayRows.erase(cell.y);
        }
        shapesChanged();
    }
}

std::optional<CellArea> Tilemap::usedArea() const {
    std::optional<CellArea> area;
    for (const auto& [position, chunk] : chunks_) {
        for (int i = 0; i < chunkSize * chunkSize; ++i) {
            if (chunk.tiles[static_cast<std::size_t>(i)] != empty) {
                const Cell cell{position.x * chunkSize + i % chunkSize, position.y * chunkSize + i / chunkSize};
                area = area ? area->including({cell, cell}) : CellArea{cell, cell};
            }
        }
    }
    return area;
}

std::optional<std::vector<Cell>> Tilemap::chunksChangedSince(std::uint64_t revision) const {
    if (revision < wholeRevision_) {
        return std::nullopt;
    }
    std::vector<Cell> changed;
    if (revision < revision_) {
        for (const auto& [chunk, last] : chunkRevisions_) {
            if (last > revision) {
                changed.push_back(chunk);
            }
        }
    }
    return changed;
}

std::vector<Cell> Tilemap::chunks() const {
    std::vector<Cell> found;
    found.reserve(chunks_.size());
    for (const auto& [position, chunk] : chunks_) {
        found.push_back(position);
    }
    return found;
}

void Tilemap::readChunk(Cell chunk, std::span<int, chunkSize * chunkSize> tiles) const {
    const auto it = chunks_.find(chunk);
    if (it == chunks_.end()) {
        std::ranges::fill(tiles, empty);
    } else {
        std::ranges::transform(it->second.tiles, tiles.begin(), numberOf);
    }
}

void Tilemap::setOpacity(float opacity) {
    if (opacity != opacity_) {
        opacity_ = opacity;
        forgetSprites();
    }
}

void Tilemap::setDimming(float dimming) {
    if (dimming != dimming_) {
        dimming_ = dimming;
        forgetSprites();
    }
}

void Tilemap::setSolid(bool solid) {
    if (solid != isSolid_) {
        isSolid_ = solid;
        collisionChanged();
    }
}

std::tuple<int, int> Tilemap::worldToCell(Vec2 position) const {
    const auto inverse = transform().worldMatrix().inverse();
    if (!inverse) {
        return {0, 0};
    }
    const Vec2 local = inverse->transformPoint(position);
    const Vec2 size = usedCellSize();
    const auto whole = [](float value) {
        constexpr double limit = 2147483520.0;
        return static_cast<int>(std::clamp(std::floor(static_cast<double>(value)), -limit, limit));
    };
    return {whole(local.x / size.x), whole(local.y / size.y)};
}

Vec2 Tilemap::usedCellSize() const {
    if (cellSize_) {
        return *cellSize_;
    }
    const auto* rendering = world().service<dalmatian::RenderingService>();
    if (!tileset_ || !rendering) {
        return {1.0f, 1.0f};
    }
    const auto [width, height] = tileset_->tileSize();
    return Vec2{static_cast<float>(width), static_cast<float>(height)} / rendering->pixelsPerUnit();
}

const Tilemap::Solid& Tilemap::solid() const {
    solid_->outlines.update([this](Cell cell) { return solid_->shapeOf(codeAt(cell)); }, world().assets().jobs());
    return *solid_;
}

std::vector<boxer::ShapeGroup> Tilemap::shapeGroups() const {
    std::vector<boxer::ShapeGroup> groups;
    const auto& chunks = solid().outlines.chunks();
    groups.reserve(chunks.size() + solid_->oneWayRows.size());
    for (const auto& [position, chunk] : chunks) {
        groups.push_back({groupOf(position), chunk.version});
    }
    for (const auto& [y, row] : solid_->oneWayRows) {
        groups.push_back({groupOfRow(y), row.version});
    }
    return groups;
}

std::vector<boxer::ColliderShape> Tilemap::shapesIn(std::uint64_t group) const {
    using boxer::ColliderShape;
    std::vector<ColliderShape> shapes;
    const Vec2 size = usedCellSize();
    if ((group & rowGroups) == 0) {
        const auto& chunks = solid().outlines.chunks();
        const auto found = chunks.find(chunkOfGroup(group));
        if (found == chunks.end()) {
            return shapes;
        }
        for (const Outlines::Line& line : found->second.lines) {
            ColliderShape& shape = shapes.emplace_back();
            shape.kind = line.closed ? ColliderShape::Kind::Chain : ColliderShape::Kind::OpenChain;
            shape.points.reserve(line.points.size());
            for (const TilePoint point : line.points) {
                shape.points.push_back({static_cast<float>(static_cast<double>(point.x) / TileShape::unit * size.x),
                                        static_cast<float>(static_cast<double>(point.y) / TileShape::unit * size.y)});
            }
        }
        return shapes;
    }
    const std::int32_t y = rowOfGroup(group);
    const auto row = solid_->oneWayRows.find(y);
    if (row == solid_->oneWayRows.end()) {
        return shapes;
    }
    // Each unbroken row is one thin box along the top, so there are no seams within it.
    constexpr float thickness = 0.25f;
    const auto& columns = row->second.columns;
    for (auto it = columns.begin(); it != columns.end();) {
        const std::int32_t first = *it;
        std::int32_t end = first;
        while (it != columns.end() && *it == end) {
            ++end;
            ++it;
        }
        const float left = static_cast<float>(first) * size.x;
        const float right = static_cast<float>(end) * size.x;
        const float top = static_cast<float>(y + 1) * size.y;
        const float bottom = top - thickness * size.y;
        ColliderShape& shape = shapes.emplace_back();
        shape.kind = ColliderShape::Kind::Polygon;
        shape.points = {{left, bottom}, {right, bottom}, {right, top}, {left, top}};
        shape.oneWay = true;
    }
    return shapes;
}

std::vector<boxer::ColliderShape> Tilemap::shapes() const {
    std::vector<boxer::ColliderShape> all;
    for (const boxer::ShapeGroup& group : shapeGroups()) {
        std::vector<boxer::ColliderShape> shapes = shapesIn(group.id);
        std::ranges::move(shapes, std::back_inserter(all));
    }
    return all;
}

collie::Var Tilemap::getTileProperty(int x, int y, const std::string& name) const {
    const int tile = getTile(x, y);
    if (tile == empty || !tileset_) {
        return {};
    }
    const auto& properties = tileset_->tile(tile).properties;
    const auto it = properties.find(name);
    if (it == properties.end()) {
        return {};
    }
    // Lua would print 1.0 otherwise.
    const std::int64_t* whole = it->second.asInt();
    return whole ? collie::Var(*whole) : propertyValue(it->second);
}

std::vector<Cell> Tilemap::findTiles(const std::string& name, const collie::Var& value) const {
    std::vector<Cell> cells;
    if (!tileset_) {
        return cells;
    }
    const std::int64_t* whole = std::get_if<std::int64_t>(&value.data);
    const collie::Var searched = whole ? collie::Var(static_cast<double>(*whole)) : value;
    std::set<int> wanted;
    for (const Tileset::Part& part : tileset_->parts()) {
        for (const auto& [number, tile] : part.tileset().tiles()) {
            const auto it = tile.properties.find(name);
            const std::int64_t global = std::int64_t{part.first} + number;
            if (global < part.end && it != tile.properties.end() && propertyValue(it->second) == searched) {
                wanted.insert(static_cast<int>(global));
            }
        }
    }
    if (wanted.empty()) {
        return cells;
    }
    for (const auto& [position, chunk] : chunks_) {
        for (int i = 0; i < chunkSize * chunkSize; ++i) {
            if (wanted.contains(numberOf(chunk.tiles[static_cast<std::size_t>(i)]))) {
                cells.push_back({position.x * chunkSize + i % chunkSize, position.y * chunkSize + i / chunkSize});
            }
        }
    }
    std::ranges::sort(cells, [](Cell a, Cell b) { return a.y != b.y ? a.y < b.y : a.x < b.x; });
    return cells;
}

void Tilemap::rebuildSprites(Cell position, const Chunk& chunk, const Affine2& matrix, Vec2 cellSize) const {
    chunk.batches.clear();
    std::vector<std::size_t> batchOf(tileset_->parts().size(), std::size_t{0});  // 0 for none, or one more than its place
    for (int row = 0; row < chunkSize; ++row) {
        for (Batch& batch : chunk.batches) {
            batch.rows[static_cast<std::size_t>(row)] = static_cast<std::uint32_t>(batch.sprites.size());
        }
        for (int column = 0; column < chunkSize; ++column) {
            const std::int32_t code = chunk.tiles[static_cast<std::size_t>(row * chunkSize + column)];
            const auto place = code < 0 ? std::nullopt : tileset_->placeOf(numberOf(code));
            if (!place) {
                continue;
            }
            const Tileset& tileset = tileset_->parts()[place->part].tileset();
            const Rect region = tileset.region(place->number);
            if (region.width <= 0 || !tileset.texture()) {
                continue;
            }
            std::size_t& known = batchOf[place->part];
            if (known == 0) {
                chunk.batches.push_back({.part = place->part, .place = tileset.texture()->place()});
                known = chunk.batches.size();
            }
            const Rect local{static_cast<float>(position.x * chunkSize + column) * cellSize.x,
                             static_cast<float>(position.y * chunkSize + row) * cellSize.y, cellSize.x, cellSize.y};
            const std::size_t orientation = orientationOf(code);
            auto& sprites = chunk.batches[known - 1].sprites;
            sprites.push_back(dalmatian::makeSprite(matrix, local, region, *tileset.texture(),
                                                    {1.0f, 1.0f, 1.0f, opacity_ * dimming_}, (orientation & 1) != 0));
            turn(sprites.back(), orientation / 2);
        }
    }
    for (Batch& batch : chunk.batches) {
        batch.rows[chunkSize] = static_cast<std::uint32_t>(batch.sprites.size());
    }
    chunk.matrix = matrix;
    chunk.cellSize = cellSize;
    chunk.drawn = true;
}

// Whether every image is still at the same place on the GPU.
bool Tilemap::isUpToDate(const Chunk& chunk) const {
    return chunk.drawn && std::ranges::all_of(chunk.batches, [&](const Batch& batch) {
               const auto& texture = tileset_->parts()[batch.part].tileset().texture();
               return texture && batch.place == texture->place();
           });
}

void Tilemap::draw(const dalmatian::Renderer2D& renderer, const Affine2& matrix, const Rect& visible,
                   const dalmatian::SortKey& key, dalmatian::RenderList& list) const {
    if (!tileset_ || opacity_ * dimming_ <= 0.0f) {
        return;
    }
    const Vec2 size = usedCellSize();
    const Vec2 area = size * static_cast<float>(chunkSize);
    for (const auto& [position, chunk] : chunks_) {
        const Rect local{static_cast<float>(position.x) * area.x, static_cast<float>(position.y) * area.y, area.x,
                         area.y};
        if (!visible.overlaps(matrix.transformBounds(local))) {
            continue;
        }
        if (!isUpToDate(chunk) || chunk.matrix != matrix || chunk.cellSize != size) {
            rebuildSprites(position, chunk, matrix, size);
        }
        for (const Batch& batch : chunk.batches) {
            auto material = dalmatian::Material::of(*tileset_->parts()[batch.part].tileset().texture());
            material_.apply(material, renderer);
            if (key.item != creationIndex()) {
                list.add(key, material, batch.sprites);
                continue;
            }
            for (int row = 0; row < chunkSize; ++row) {
                const auto index = static_cast<std::size_t>(row);
                dalmatian::SortKey rowKey = key;
                const float bottom = static_cast<float>(position.y * chunkSize + row) * size.y;
                rowKey.depth = dalmatian::depthAt(matrix.transformPoint(sortOffset_ + Vec2{0, bottom}));
                list.add(rowKey, material,
                         std::span(batch.sprites).subspan(batch.rows[index], batch.rows[index + 1] - batch.rows[index]));
            }
        }
    }
}

}  // namespace mutt::dachshund
