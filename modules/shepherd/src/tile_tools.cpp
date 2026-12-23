#include "mutt/shepherd/tile_tools.h"

#include <algorithm>
#include <format>
#include <limits>
#include <map>
#include <utility>

namespace mutt::shepherd {

using corgi::GameObject;
using dachshund::Cell;
using dachshund::CellArea;
using dachshund::CellTile;
using dachshund::Tilemap;

int TileBlock::at(std::int64_t x, std::int64_t y) const {
    const auto wrap = [](std::int64_t value, int size) { return static_cast<std::size_t>(((value % size) + size) % size); };
    return tiles[wrap(y, height) * static_cast<std::size_t>(width) + wrap(x, width)];
}

bool TileBlock::isEmpty() const {
    return std::ranges::all_of(tiles, [](int tile) { return tile == Tilemap::empty; });
}

TileBlock blockOfPalette(int first, int last, int columns) {
    const int left = std::min(first % columns, last % columns);
    const int right = std::max(first % columns, last % columns);
    const int top = std::min(first / columns, last / columns);
    const int bottom = std::max(first / columns, last / columns);
    TileBlock block{.width = right - left + 1, .height = bottom - top + 1, .tiles = {}};
    for (int row = bottom; row >= top; --row) {
        for (int column = left; column <= right; ++column) {
            block.tiles.push_back(row * columns + column);
        }
    }
    return block;
}

TileBlock blockOfMap(const Tilemap& tilemap, const CellArea& area) {
    TileBlock block{.width = static_cast<int>(area.width()), .height = static_cast<int>(area.height()), .tiles = {}};
    for (const Cell cell : cellsInRect(area)) {
        block.tiles.push_back(tilemap.getTile(cell.x, cell.y));
    }
    return block;
}

// --- Layers ------------------------------------------------------------------------------------------------------

std::vector<TileLayer> tileLayers(const SceneObjects& scene) {
    std::vector<TileLayer> layers;
    for (const auto& root : scene.scene().roots()) {
        forEachInTree(*root, [&](const GameObject& object) {
            int number = 0;
            for (corgi::Component* component : object.allComponents()) {
                if (dynamic_cast<Tilemap*>(component) && !component->isDestroyed()) {
                    ++number;
                    layers.push_back({object.fileId(), component->fileId(),
                                      number == 1 ? object.name() : std::format("{} ({})", object.name(), number)});
                }
            }
        });
    }
    return layers;
}

Result<TileLayer> addTileLayer(Document& document, const TileLayer& other) {
    const Tilemap* tilemap = findTilemap(document, other.object, other.component);
    if (!tilemap) {
        return Error(ErrorCode::NotFound, "the tile layer is gone");
    }
    const GameObject& object = tilemap->gameObject();
    const GameObject& parent = object.parent() ? *object.parent() : object;
    int order = tilemap->order();
    for (const TileLayer& layer : tileLayers(document)) {
        const Tilemap* one = findTilemap(document, layer.object, layer.component);
        const GameObject& owner = one->gameObject();
        if ((&owner == &parent || owner.parent() == &parent) && one->renderLayer() == tilemap->renderLayer()) {
            order = std::max(order, one->order());
        }
    }
    int number = 2;
    const auto isTaken = [&](const std::string& name) {
        return std::ranges::any_of(parent.children(), [&](const auto& child) { return child->name() == name; });
    };
    while (isTaken(std::format("Layer {}", number))) {
        ++number;
    }
    CommandScope edit(document, "Add Tile Layer");
    ObjectEdit layer = edit.createObject(std::format("Layer {}", number), parent.fileId());
    if (&parent != &object) {
        const auto& transform = object.transform();
        layer.set("transform.position", transform.position())
            .set("transform.rotation", transform.rotation())
            .set("transform.scale", transform.scale());
    }
    const Id64 component = layer.addComponent("Tilemap");
    if (const auto& tileset = tilemap->tileset().slot()) {
        layer.set("Tilemap.tileset", collie::AssetPointer(tileset));
    }
    // Also if the size comes from the tileset, because the new layer could get another one later.
    layer.set("Tilemap.cellSize", tilemap->usedCellSize())
        .set("Tilemap.layer", tilemap->layer())
        .set("Tilemap.renderLayer", tilemap->renderLayer())
        .set("Tilemap.order", order + 1);
    MUTT_TRY(edit.commit());
    return TileLayer{layer.id(), component, document.find(layer.id())->name()};
}

Result<TileLayer> addTilemap(Document& document, const std::string& tileset, Vec2 position) {
    if (document.engine().assets().typeOf(tileset) != dachshund::Tileset::assetTypeName) {
        return Error(ErrorCode::InvalidArgument, "choose a tileset");
    }
    CommandScope edit(document, "Add Tilemap");
    const Id64 map = edit.createObject("Tilemap").set("transform.position", position).id();
    ObjectEdit layer = edit.createObject("Layer 1", map);
    const Id64 component = layer.addComponent("Tilemap");
    layer.set("Tilemap.tileset", collie::AssetPointer(document.engine().assets().loadUntyped(
                                     {{}, tileset}, dachshund::Tileset::assetTypeName, "the editor")));
    MUTT_TRY(edit.commit());
    return TileLayer{layer.id(), component, "Layer 1"};
}

// --- TileStroke --------------------------------------------------------------------------------------------------

namespace {

const char* nameOf(TileTool tool) {
    switch (tool) {
        case TileTool::Eraser: return "Erase Tiles";
        case TileTool::Rectangle: return "Paint Rectangle";
        case TileTool::Fill: return "Fill Tiles";
        case TileTool::Brush:
        case TileTool::Pick: break;
    }
    return "Paint Tiles";
}

Error tooLarge() {
    return Error(ErrorCode::InvalidArgument,
                 std::format("the area is too large. At most {} cells can be filled at once", TileStroke::mostCells));
}

}  // namespace

TileStroke::TileStroke(Document& document, const TileLayer& layer, TileTool tool, TileBlock block, Cell start,
                       const CellArea& visible)
    : document_(document), layer_(layer), tool_(tool), block_(std::move(block)), start_(start), last_(start) {
    if (tool == TileTool::Pick) {
        return;
    }
    edit_ = std::make_unique<CommandScope>(document, nameOf(tool));
    switch (tool) {
        case TileTool::Rectangle: drawRectangle(); break;
        case TileTool::Fill: fill(visible); break;
        default: stamp(start); break;
    }
}

void TileStroke::set(const std::vector<CellTile>& cells) {
    if (!cells.empty()) {
        edit_->object(layer_.object).setTiles(layer_.component, cells);
    }
}

void TileStroke::stamp(Cell cell) {
    if (tool_ == TileTool::Eraser) {
        set({{cell, Tilemap::empty}});
        return;
    }
    // The pointer is at the top left of the block. The pattern stays where the stroke began, so that a block that is
    // dragged along does not cut off what it has painted before.
    std::vector<CellTile> cells;
    for (int row = 0; row < block_.height; ++row) {
        for (int column = 0; column < block_.width; ++column) {
            const Cell target{cell.x + column, cell.y - row};
            const int tile = block_.at(std::int64_t{target.x} - start_.x,
                                       std::int64_t{target.y} - start_.y + block_.height - 1);
            if (tile != Tilemap::empty) {
                cells.push_back({target, tile});
            }
        }
    }
    set(cells);
}

void TileStroke::drawRectangle() {
    set(std::exchange(covered_, {}));
    error_.reset();
    const CellArea covers = area();
    if (covers.count() > mostCells) {
        error_ = tooLarge();
        return;
    }
    const Tilemap* tilemap = findTilemap(document_, layer_.object, layer_.component);
    if (!tilemap) {
        return;
    }
    std::vector<CellTile> cells;
    for (const Cell cell : cellsInRect(covers)) {
        const int tile = block_.at(std::int64_t{cell.x} - covers.low.x,
                                   std::int64_t{cell.y} - covers.high.y + block_.height - 1);
        if (tile != Tilemap::empty) {
            covered_.push_back({cell, tilemap->getTile(cell.x, cell.y)});
            cells.push_back({cell, tile});
        }
    }
    set(cells);
}

void TileStroke::fill(const CellArea& visible) {
    const Tilemap* tilemap = findTilemap(document_, layer_.object, layer_.component);
    if (!tilemap) {
        return;
    }
    const auto used = tilemap->usedArea();
    const auto connected = connectedCells(*tilemap, start_, used ? used->including(visible) : visible,
                                          static_cast<std::size_t>(mostCells));
    if (!connected) {
        error_ = tooLarge();
        return;
    }
    std::vector<CellTile> cells;
    for (const Cell cell : *connected) {
        const int tile = block_.at(std::int64_t{cell.x} - start_.x,
                                   std::int64_t{cell.y} - start_.y + block_.height - 1);
        if (tile != Tilemap::empty) {
            cells.push_back({cell, tile});
        }
    }
    set(cells);
}

void TileStroke::moveTo(Cell cell) {
    if (cell == last_) {
        return;
    }
    const Cell before = std::exchange(last_, cell);
    if (tool_ == TileTool::Rectangle) {
        drawRectangle();
    } else if (tool_ == TileTool::Brush || tool_ == TileTool::Eraser) {
        for (const Cell between : dachshund::cellsInLine(before, cell)) {
            stamp(between);
        }
    }
}

Result<void> TileStroke::commit() {
    if (!edit_) {
        return {};
    }
    const auto edit = std::exchange(edit_, nullptr);
    if (error_) {
        return *error_;
    }
    return edit->commit();
}

void TileStroke::cancel() {
    edit_.reset();
}

}  // namespace mutt::shepherd
