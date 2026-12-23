#include "mutt/dachshund/tilemap.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <format>
#include <limits>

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

}  // namespace

Tilemap::Tilemap() : outlines_(std::make_unique<Outlines>()) {}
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

Tile::Collision Tilemap::collisionOf(int tile) const {
    const Tileset* tileset = tileset_.get();
    return tileset && tile != empty ? tileset->tile(tile).collision : Tile::Collision::None;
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
    outlines_->clear();
    for (const auto& [position, chunk] : chunks_) {
        for (int i = 0; i < chunkSize * chunkSize; ++i) {
            if (collisionOf(chunk.tiles[static_cast<std::size_t>(i)]) == Tile::Collision::Full) {
                outlines_->set({position.x * chunkSize + i % chunkSize, position.y * chunkSize + i / chunkSize}, true);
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
    shapesChanged();
    return {};
}

std::shared_ptr<const collie::Value> Tilemap::cells() const {
    if (chunks_.empty()) {
        return nullptr;
    }
    collie::Object object;
    for (const auto& [position, chunk] : chunks_) {
        collie::Array tiles;
        tiles.reserve(chunk.tiles.size());
        for (const std::int32_t tile : chunk.tiles) {
            tiles.emplace_back(tile);
        }
        object.set(std::format("{},{}", position.x, position.y), std::move(tiles));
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
            const collie::Array* tiles = value.asArray();
            if (!tiles || tiles->size() != std::size_t{chunkSize} * chunkSize) {
                return invalid(std::format("the chunk \"{}\" must be a list of {} tiles", name, chunkSize * chunkSize));
            }
            Chunk chunk;
            for (std::size_t i = 0; i < tiles->size(); ++i) {
                const std::int64_t* tile = (*tiles)[i].asInt();
                if (!tile || *tile < empty || *tile > std::numeric_limits<std::int32_t>::max()) {
                    return invalid(std::format("item {} of the chunk \"{}\" is not the number of a tile", i + 1, name));
                }
                chunk.tiles[i] = static_cast<std::int32_t>(*tile);
                chunk.used += chunk.tiles[i] != empty ? 1 : 0;
            }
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

Result<void> Tilemap::setTile(int x, int y, int tile) {
    const auto count = tileset_ ? tileset_->tileCount() : std::nullopt;
    if (tile < empty || (count && tile >= *count)) {
        return Error(ErrorCode::InvalidArgument,
                     count ? std::format("there is no tile {}. The tileset has {} tiles, and {} is an empty cell", tile,
                                         *count, empty)
                           : std::format("{} is not the number of a tile", tile));
    }
    const Cell cell{x, y};
    auto it = chunks_.find(chunkOf(cell));
    if (it == chunks_.end()) {
        if (tile == empty) {
            return {};
        }
        it = chunks_.try_emplace(chunkOf(cell)).first;
    }
    Chunk& chunk = it->second;
    std::int32_t& current = chunk.tiles[indexIn(cell)];
    if (current == tile) {
        return {};
    }
    const Tile::Collision before = collisionOf(current);
    const Tile::Collision after = collisionOf(tile);
    chunk.used += (tile != empty ? 1 : 0) - (current != empty ? 1 : 0);
    current = tile;
    chunk.drawn = false;
    if (chunk.used == 0) {
        chunks_.erase(it);
    }
    if (before != after || after == Tile::Collision::Polygon) {
        outlines_->set(cell, after == Tile::Collision::Full);
        shapesChanged();
    }
    return {};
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

std::vector<boxer::ColliderShape> Tilemap::shapes() const {
    using boxer::ColliderShape;
    std::vector<ColliderShape> shapes;
    const Tileset* tileset = tileset_.get();
    if (!tileset) {
        return shapes;
    }
    const Vec2 size = usedCellSize();
    outlines_->update();
    outlines_->each([&](const Outlines::Loop& loop) {
        ColliderShape shape{.kind = ColliderShape::Kind::Chain};
        for (const Cell corner : loop) {
            shape.points.push_back({static_cast<float>(corner.x) * size.x, static_cast<float>(corner.y) * size.y});
        }
        shapes.push_back(std::move(shape));
    });

    const Vec2 scale{size.x / static_cast<float>(tileset->tileSize().width),
                     size.y / static_cast<float>(tileset->tileSize().height)};
    for (const auto& [position, chunk] : chunks_) {
        for (int i = 0; i < chunkSize * chunkSize; ++i) {
            const int number = chunk.tiles[static_cast<std::size_t>(i)];
            if (collisionOf(number) != Tile::Collision::Polygon) {
                continue;
            }
            const Vec2 corner{static_cast<float>(position.x * chunkSize + i % chunkSize) * size.x,
                              static_cast<float>(position.y * chunkSize + i / chunkSize) * size.y};
            ColliderShape shape{.kind = ColliderShape::Kind::Polygon};
            for (const Vec2 point : tileset->tile(number).polygon) {
                shape.points.push_back(corner + Vec2{point.x * scale.x, point.y * scale.y});
            }
            shapes.push_back(std::move(shape));
        }
    }
    return shapes;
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
            chunk.sprites.push_back(dalmatian::makeSprite(matrix, local, region, image, Color::white()));
        }
    }
    chunk.rows[chunkSize] = static_cast<std::uint32_t>(chunk.sprites.size());
    chunk.matrix = matrix;
    chunk.cellSize = cellSize;
    chunk.place = image.place();
    chunk.drawn = true;
}

void Tilemap::draw(const Affine2& matrix, const Rect& visible, int layer, dalmatian::RenderList& list) const {
    if (!tileset_ || !tileset_->texture()) {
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
        list.add({layer, order_, creationIndex()}, dalmatian::Material::of(texture), chunk.sprites);
    }
}

}  // namespace mutt::dachshund
