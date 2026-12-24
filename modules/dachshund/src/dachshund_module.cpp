#include "mutt/dachshund/dachshund_module.h"

#include <utility>
#include <vector>

#include "mutt/corgi/game_object.h"
#include "mutt/corgi/world.h"
#include "mutt/dachshund/map_object.h"
#include "mutt/dachshund/tilemap.h"
#include "mutt/dalmatian/rendering_service.h"

namespace mutt::dachshund {
namespace {

using collie::Attr;

class TilemapSource final : public dalmatian::RenderSource {
public:
    explicit TilemapSource(const dalmatian::RenderingService& service) : service_(service) {}
    void collect(corgi::World& world, const dalmatian::CollectContext& context, dalmatian::RenderList& list) override {
        world.each<Tilemap>([&](Tilemap& tilemap) {
            tilemap.updateTileset();
            const Affine2 matrix = tilemap.transform().renderMatrix(context.alpha);
            tilemap.draw(service_.renderer(), matrix, context.visible,
                         service_.sortKey(tilemap.renderLayerName(), tilemap, tilemap.order(),
                                          matrix.transformPoint(tilemap.sortOffset()), context.alpha),
                         list);
        });
    }

private:
    const dalmatian::RenderingService& service_;
};

// Before physics, because a new version of a tileset can change what is solid.
class TilesetSystem final : public corgi::System {
public:
    corgi::Phase phase() const override { return corgi::Phase::Input; }
    void run(corgi::World& world, const corgi::FrameTime&) override {
        world.each<Tilemap>([](Tilemap& tilemap) { tilemap.updateTileset(); });
    }
};

// Version 1 of scenes and prefabs has a list of numbers for each chunk.
void convertChunks(collie::Value& cells) {
    collie::Object* chunks = cells.asObject();
    if (!chunks) {
        return;
    }
    for (auto& [name, value] : *chunks) {
        const collie::Array* list = value.asArray();
        if (!list) {
            continue;
        }
        std::vector<PlacedTile> tiles;
        for (const collie::Value& item : *list) {
            const std::int64_t* tile = item.asInt();
            if (!tile || *tile < Tilemap::empty || *tile >= Tileset::mostTiles) {
                break;
            }
            tiles.emplace_back(static_cast<int>(*tile));
        }
        // Anything else is left as it is, and reported when the tilemap reads it.
        if (tiles.size() == list->size()) {
            value = writeTiles(tiles);
        }
    }
}

// Finds tilemaps wherever they are, also in what a prefab instance adds or changes.
void convertTilemaps(collie::Value& value) {
    if (collie::Array* list = value.asArray()) {
        for (collie::Value& item : *list) {
            convertTilemaps(item);
        }
        return;
    }
    collie::Object* object = value.asObject();
    if (!object) {
        return;
    }
    const auto is = [&](std::string_view key, std::string_view text) {
        const collie::Value* found = object->find(key);
        return found && found->asString() && *found->asString() == text;
    };
    if (is("type", "Tilemap")) {
        collie::Value* properties = object->find("properties");
        if (collie::Value* cells = properties && properties->asObject() ? properties->asObject()->find("cells") : nullptr) {
            convertChunks(*cells);
        }
        return;
    }
    if (collie::Value* changed = object->find("value"); changed && object->contains("component") && is("property", "cells")) {
        convertChunks(*changed);
        return;
    }
    for (auto& [key, item] : *object) {
        convertTilemaps(item);
    }
}

}  // namespace

void DachshundModule::registerTypes(collie::TypeRegistry& registry) {
    for (const char* format : {"mutt.scene", "mutt.prefab"}) {
        registry.migrations().add(format, 1, [](collie::Value& file) -> Result<void> {
            convertTilemaps(file);
            return {};
        });
    }
    registry.struct_<Cell>("Cell")
        .description("The place of a tile.")
        .property("x", &Cell::x, Attr::tooltip("The column, which increases to the right"))
        .property("y", &Cell::y, Attr::tooltip("The row, which increases up"));
    registry.struct_<TileOrientation>("TileOrientation")
        .description("How a tile lies in its cell.")
        .property("flipX", &TileOrientation::flipX, Attr::tooltip("Mirrors left and right, before it is turned"))
        .property("rotation", &TileOrientation::rotation,
                  Attr::tooltip("Counterclockwise: 0, 90, 180, or 270 degrees. Only square tiles can lie on their side"));
    registry.component<Tilemap>("Tilemap")
        .category("Tiles")
        .base<boxer::Collider>()
        .description("A grid of tiles that is drawn, and solid where its tileset says so.")
        .property("tileset", &Tilemap::tileset, &Tilemap::setTileset)
        .property("cellSize", &Tilemap::cellSize, &Tilemap::setCellSize,
                  Attr::tooltip("World units per tile. The size of the tile in pixels decides if empty"))
        .property("renderLayer", &Tilemap::renderLayer, &Tilemap::setRenderLayer,
                  Attr::tooltip("A render layer"), Attr::choices("renderLayers"))
        .property("order", &Tilemap::order, &Tilemap::setOrder,
                  Attr::tooltip("Higher values are drawn on top within a layer"))
        .property("sortOffset", &Tilemap::sortOffset, &Tilemap::setSortOffset,
                  Attr::tooltip("From the bottom of each row to its foot, in a layer that is sorted by height"))
        .property("material", &Tilemap::material, &Tilemap::setMaterial,
                  Attr::tooltip("Draws with a shader of the project"))
        .method("setValue",
                [](Tilemap& component, const std::string& name, const collie::PlainValue& value) {
                    return component.setValue(name, value.value);
                },
                {"name", "value"},
                "Changes a value of the material for this component only: a number, a Vec2, a Color, or a list of up to "
                "four numbers.")
        .method("clearValues", &Tilemap::clearValues, {}, "Goes back to the values of the material.")
        .property("opacity", &Tilemap::opacity, &Tilemap::setOpacity, Attr::min(0), Attr::max(1),
                  Attr::tooltip("0 hides the tiles, which stay solid"))
        .property("solid", &Tilemap::isSolid, &Tilemap::setSolid,
                  Attr::tooltip("Makes tiles solid that have no collision in their tileset"))
        .property("cells", &Tilemap::cells, &Tilemap::setCells)
        .method("getTile", &Tilemap::getTile, {"x", "y"}, "The number of the tile in a cell, or -1 if it is empty.")
        .method("setTile", &Tilemap::setTile, {"x", "y", "tile", "orientation"},
                "Changes a cell. -1 empties it. The orientation is optional, such as { flipX = true, rotation = 90 }. "
                "Collision changes before the next physics step.")
        .method("getTileOrientation", &Tilemap::getTileOrientation, {"x", "y"},
                "How the tile in a cell is mirrored and turned, or nil if it is empty.")
        .method("worldToCell", &Tilemap::worldToCell, {"position"},
                "The column and the row of the cell at a world position.")
        .method("getTileProperty", &Tilemap::getTileProperty, {"x", "y", "name"},
                "A value that the tileset gives to the tile in a cell, or nil.")
        .method("findTiles", &Tilemap::findTiles, {"name", "value"},
                "Every cell whose tile has this value, in rows from the bottom up.");
    registry.struct_<MapProperty>("MapProperty")
        .description("A value that a map gives to one of its objects. Read it with get.")
        .property("name", &MapProperty::name, Attr::tooltip("The name that get finds it by"))
        .property("text", &MapProperty::text, Attr::tooltip("Only for text, and for files, which are paths in the project"))
        .property("number", &MapProperty::number, Attr::tooltip("Only for numbers"))
        .property("flag", &MapProperty::flag, Attr::tooltip("Only for true and false"))
        .property("color", &MapProperty::color, Attr::tooltip("Only for colours"))
        .property("object", &MapProperty::object, Attr::tooltip("Only for references to other objects"));
    registry.component<MapObject>("MapObject")
        .category("Tiles")
        .description("What an imported map says about an object: an area, a line, or a place, with values for scripts.")
        .property("kind", &MapObject::kind, Attr::tooltip("What the object stands for, such as chest"))
        .property("size", &MapObject::size, Attr::tooltip("In world units. The object is in the middle"))
        .property("points", &MapObject::points, Attr::tooltip("The corners of a line or a polygon"))
        .property("closed", &MapObject::closed, Attr::tooltip("Whether the last point is joined to the first"))
        .property("properties", &MapObject::properties, Attr::tooltip("Values for scripts"))
        .method("get", &MapObject::get, {"name"}, "A value that the map gives to this object, or nil.");
}

void DachshundModule::registerLoaders(labrador::AssetManager& assets) {
    assets.addLoader<Tileset>("tileset", {".tileset"}, std::make_unique<TilesetLoader>());
}

void DachshundModule::addSystems(corgi::World& world) {
    auto& rendering = *world.service<dalmatian::RenderingService>();
    rendering.addSource(std::make_unique<TilemapSource>(rendering));
    world.addSystem<TilesetSystem>();
}

}  // namespace mutt::dachshund
