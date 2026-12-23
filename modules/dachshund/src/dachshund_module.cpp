#include "mutt/dachshund/dachshund_module.h"

#include "mutt/corgi/game_object.h"
#include "mutt/corgi/world.h"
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
            tilemap.draw(tilemap.transform().renderMatrix(context.alpha), context.visible,
                         service_.layerIndex(tilemap.renderLayerName(), tilemap), list);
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

}  // namespace

void DachshundModule::registerTypes(collie::TypeRegistry& registry) {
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
        .property("cells", &Tilemap::cells, &Tilemap::setCells)
        .method("getTile", &Tilemap::getTile, {"x", "y"}, "The number of the tile in a cell, or -1 if it is empty.")
        .method("setTile", &Tilemap::setTile, {"x", "y", "tile"},
                "Changes a cell. -1 empties it. Collision changes before the next physics step.")
        .method("worldToCell", &Tilemap::worldToCell, {"position"},
                "The column and the row of the cell at a world position.");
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
