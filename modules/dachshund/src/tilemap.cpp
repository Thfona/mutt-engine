#include "mutt/dachshund/tilemap.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <format>
#include <iterator>
#include <limits>
#include <set>
#include <utility>

#include "mutt/corgi/game_object.h"
#include "mutt/corgi/world.h"
#include "mutt/dalmatian/rendering_service.h"
#include "outlines.h"

namespace mutt::dachshund {
namespace {

Error invalid(std::string text) { return Error(ErrorCode::InvalidData, std::move(text)); }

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
        if (!tile || !rest.empty() || *tile < Tilemap::empty || count < 1) {
            return invalid(std::format("\"{}\" is not the number of a tile, or a group of them such as \"4x7\"", item));
        }
        if (static_cast<std::size_t>(count) > tiles.size() - filled) {
            return invalid(std::format("there are more than {} tiles", tiles.size()));
        }
        std::ranges::fill(tiles.subspan(filled, static_cast<std::size_t>(count)), *tile);
        filled += static_cast<std::size_t>(count);
        text.remove_prefix(std::min(text.size(), item.size() + 1));
    }
    if (filled != tiles.size()) {
        return invalid(std::format("there are {} tiles instead of {}", filled, tiles.size()));
    }
    return {};
}

// All numbers are the same kind, like in Lua.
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
    std::vector<std::optional<TileShape>> shapes;  // by tile number, for those that are solid
    std::vector<bool> oneWay;                      // the same
    struct Row {
        std::set<std::int32_t> columns;
        std::uint32_t version = 0;
    };
    std::map<std::int32_t, Row> oneWayRows;
    std::uint32_t version = 0;  // never repeats, also if a row comes back

    const TileShape* shapeOf(int tile) const {
        const auto index = static_cast<std::size_t>(tile);
        return tile >= 0 && index < shapes.size() && shapes[index] ? &*shapes[index] : nullptr;
    }
    bool isOneWay(int tile) const {
        const auto index = static_cast<std::size_t>(tile);
        return tile >= 0 && index < oneWay.size() && oneWay[index];
    }
};

std::string writeTiles(std::span<const std::int32_t> tiles) {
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
        text += std::to_string(tiles[i]);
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

int Tilemap::tileAt(Cell cell) const {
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
    solid_->outlines.clear();
    solid_->shapes.clear();
    solid_->oneWay.clear();
    solid_->oneWayRows.clear();
    ++solid_->version;
    if (tileset_) {
        const auto [width, height] = tileset_->tileSize();
        for (const auto& [number, tile] : tileset_->tiles()) {
            const auto index = static_cast<std::size_t>(number);
            if (tile.oneWay) {
                solid_->oneWay.resize(std::max(solid_->oneWay.size(), index + 1));
                solid_->oneWay[index] = true;
                continue;
            }
            std::vector<Vec2> polygon = tile.polygon;
            if (tile.collision == Tile::Collision::Full) {
                const Vec2 size{static_cast<float>(width), static_cast<float>(height)};
                polygon = {{0, 0}, {size.x, 0}, size, {0, size.y}};
            }
            if (tile.collision == Tile::Collision::None) {
                continue;
            }
            float area = 0.0f;
            std::vector<TilePoint> points;
            for (std::size_t i = 0; i < polygon.size(); ++i) {
                area += cross(polygon[i], polygon[(i + 1) % polygon.size()]);
                points.push_back({std::llround(static_cast<double>(polygon[i].x) / width * TileShape::unit),
                                  std::llround(static_cast<double>(polygon[i].y) / height * TileShape::unit)});
            }
            if (area < 0.0f) {
                std::ranges::reverse(points);
            }
            solid_->shapes.resize(std::max(solid_->shapes.size(), index + 1));
            solid_->shapes[index].emplace(points);
        }
        for (const auto& [position, chunk] : chunks_) {
            bool hasSolid = false;
            for (int i = 0; i < chunkSize * chunkSize; ++i) {
                const int tile = chunk.tiles[static_cast<std::size_t>(i)];
                hasSolid = hasSolid || solid_->shapeOf(tile);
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
    for (const auto& [position, chunk] : chunks_) {
        object.set(std::format("{},{}", position.x, position.y), writeTiles(chunk.tiles));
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

int Tilemap::getTile(int x, int y) const { return tileAt({x, y}); }

Result<void> Tilemap::checkTile(int tile) const {
    const auto count = tileset_ ? tileset_->tileCount() : std::nullopt;
    if (tile < empty || (count && tile >= *count)) {
        return Error(ErrorCode::InvalidArgument,
                     count ? std::format("there is no tile {}. The tileset has {} tiles, and {} is an empty cell", tile,
                                         *count, empty)
                           : std::format("{} is not the number of a tile", tile));
    }
    return {};
}

Result<void> Tilemap::setTile(int x, int y, int tile) {
    MUTT_TRY(checkTile(tile));
    replace({x, y}, tile);
    return {};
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
        replace(cell.cell, cell.tile);
    }
}

// Outlines are only marked here, and calculated once when the simulation or the editor asks for them.
void Tilemap::replace(Cell cell, int tile) {
    auto it = chunks_.find(chunkOf(cell));
    if (it == chunks_.end()) {
        if (tile == empty) {
            return;
        }
        it = chunks_.try_emplace(chunkOf(cell)).first;
    }
    Chunk& chunk = it->second;
    std::int32_t& current = chunk.tiles[indexIn(cell)];
    if (current == tile) {
        return;
    }
    const TileShape* before = solid_->shapeOf(current);
    const TileShape* after = solid_->shapeOf(tile);
    const bool wasOneWay = solid_->isOneWay(current);
    const bool isOneWay = solid_->isOneWay(tile);
    chunk.used += (tile != empty ? 1 : 0) - (current != empty ? 1 : 0);
    current = tile;
    chunk.drawn = false;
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

void Tilemap::setOpacity(float opacity) {
    if (opacity != opacity_) {
        opacity_ = opacity;
        forgetSprites();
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
    solid_->outlines.update([this](Cell cell) { return solid_->shapeOf(tileAt(cell)); }, world().assets().jobs());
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
    const int tile = tileAt({x, y});
    if (tile == empty || !tileset_) {
        return {};
    }
    const auto& properties = tileset_->tile(tile).properties;
    const auto it = properties.find(name);
    return it == properties.end() ? collie::Var() : propertyValue(it->second);
}

std::vector<Cell> Tilemap::findTiles(const std::string& name, const collie::Var& value) const {
    std::vector<Cell> cells;
    if (!tileset_) {
        return cells;
    }
    const std::int64_t* whole = std::get_if<std::int64_t>(&value.data);
    const collie::Var searched = whole ? collie::Var(static_cast<double>(*whole)) : value;
    std::set<int> wanted;
    for (const auto& [number, tile] : tileset_->tiles()) {
        const auto it = tile.properties.find(name);
        if (it != tile.properties.end() && propertyValue(it->second) == searched) {
            wanted.insert(number);
        }
    }
    if (wanted.empty()) {
        return cells;
    }
    for (const auto& [position, chunk] : chunks_) {
        for (int i = 0; i < chunkSize * chunkSize; ++i) {
            if (wanted.contains(chunk.tiles[static_cast<std::size_t>(i)])) {
                cells.push_back({position.x * chunkSize + i % chunkSize, position.y * chunkSize + i / chunkSize});
            }
        }
    }
    std::ranges::sort(cells, [](Cell a, Cell b) { return a.y != b.y ? a.y < b.y : a.x < b.x; });
    return cells;
}

void Tilemap::rebuildSprites(Cell position, const Chunk& chunk, const Affine2& matrix, Vec2 cellSize) const {
    const Tileset& tileset = *tileset_;
    const dalmatian::Texture& image = *tileset.texture();
    chunk.sprites.clear();
    for (int row = 0; row < chunkSize; ++row) {
        chunk.rows[static_cast<std::size_t>(row)] = static_cast<std::uint32_t>(chunk.sprites.size());
        for (int column = 0; column < chunkSize; ++column) {
            const int tile = chunk.tiles[static_cast<std::size_t>(row * chunkSize + column)];
            const Rect region = tile == empty ? Rect{} : tileset.region(tile);
            if (region.width <= 0) {
                continue;
            }
            const Rect local{static_cast<float>(position.x * chunkSize + column) * cellSize.x,
                             static_cast<float>(position.y * chunkSize + row) * cellSize.y, cellSize.x, cellSize.y};
            chunk.sprites.push_back(dalmatian::makeSprite(matrix, local, region, image, {1.0f, 1.0f, 1.0f, opacity_}));
        }
    }
    chunk.rows[chunkSize] = static_cast<std::uint32_t>(chunk.sprites.size());
    chunk.matrix = matrix;
    chunk.cellSize = cellSize;
    chunk.place = image.place();
    chunk.drawn = true;
}

void Tilemap::draw(const Affine2& matrix, const Rect& visible, const dalmatian::SortKey& key,
                   dalmatian::RenderList& list) const {
    if (!tileset_ || !tileset_->texture() || opacity_ <= 0.0f) {
        return;
    }
    const dalmatian::Texture& texture = *tileset_->texture();
    const Vec2 size = usedCellSize();
    const Vec2 area = size * static_cast<float>(chunkSize);
    for (const auto& [position, chunk] : chunks_) {
        const Rect local{static_cast<float>(position.x) * area.x, static_cast<float>(position.y) * area.y, area.x,
                         area.y};
        if (!visible.overlaps(matrix.transformBounds(local))) {
            continue;
        }
        if (!chunk.drawn || chunk.matrix != matrix || chunk.cellSize != size || chunk.place != texture.place()) {
            rebuildSprites(position, chunk, matrix, size);
        }
        if (key.item != creationIndex()) {
            list.add(key, dalmatian::Material::of(texture), chunk.sprites);
            continue;
        }
        for (int row = 0; row < chunkSize; ++row) {
            const auto index = static_cast<std::size_t>(row);
            dalmatian::SortKey rowKey = key;
            const float bottom = static_cast<float>(position.y * chunkSize + row) * size.y;
            rowKey.depth = dalmatian::depthAt(matrix.transformPoint(sortOffset_ + Vec2{0, bottom}));
            list.add(rowKey, dalmatian::Material::of(texture),
                     std::span(chunk.sprites).subspan(chunk.rows[index], chunk.rows[index + 1] - chunk.rows[index]));
        }
    }
}

}  // namespace mutt::dachshund
