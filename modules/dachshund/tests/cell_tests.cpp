#include "mutt/dachshund/cells.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <limits>

#include "tile_fixture.h"

using namespace mutt;
using namespace mutt::dachshund;
using namespace mutt::dachshund::test;

TEST_CASE("a line between two cells has no gaps") {
    const Cell from{2, -1};
    const Cell to = GENERATE(Cell{2, -1}, Cell{9, -1}, Cell{2, 7}, Cell{12, 3}, Cell{-5, -20}, Cell{-3, 4});
    const std::vector<Cell> line = cellsInLine(from, to);
    CHECK(line.front() == from);
    CHECK(line.back() == to);
    CHECK(static_cast<int>(line.size()) == std::max(std::abs(to.x - from.x), std::abs(to.y - from.y)) + 1);
    for (std::size_t i = 1; i < line.size(); ++i) {
        CHECK(std::max(std::abs(line[i].x - line[i - 1].x), std::abs(line[i].y - line[i - 1].y)) == 1);
    }
}

TEST_CASE("an area has all cells between two corners") {
    const CellArea area = CellArea::between({3, -1}, {1, 0});
    CHECK(area.count() == 6);
    CHECK(cellsInRect(area) == std::vector<Cell>{{1, -1}, {2, -1}, {3, -1}, {1, 0}, {2, 0}, {3, 0}});
    CHECK(area.including({{0, 5}, {0, 5}}) == CellArea{{0, -1}, {3, 5}});
    // The largest areas do not overflow.
    constexpr int most = std::numeric_limits<std::int32_t>::max();
    CHECK(CellArea::between({-most, 0}, {most, 0}).count() == std::int64_t{2} * most + 1);
}

TEST_CASE("connected cells hold the same tile and are not joined at corners") {
    Tiles tiles;
    Tilemap& map = tiles.map();
    paint(map, {"##..#",
                "#.#.#",
                "##..#"});
    const CellArea area{{-1, -1}, {5, 3}};

    auto ring = connectedCells(map, {0, 0}, area, 100);
    REQUIRE(ring);
    std::ranges::sort(*ring);
    CHECK(*ring == std::vector<Cell>{{0, 0}, {0, 1}, {0, 2}, {1, 0}, {1, 2}});

    // The hole is only joined to the outside at a corner.
    CHECK(connectedCells(map, {1, 1}, area, 100)->size() == 1);
    // An empty area ends at the edge.
    const auto outside = connectedCells(map, {-1, -1}, area, 100);
    REQUIRE(outside);
    CHECK(outside->size() == 7 * 5 - 9 - 1);  // without the hole
    CHECK_FALSE(connectedCells(map, {-1, -1}, area, 10));
    CHECK(connectedCells(map, {6, 0}, area, 100)->empty());
}

TEST_CASE("many cells are changed at once, or none if a tile does not exist") {
    Tiles tiles;
    Tilemap& map = tiles.map();
    REQUIRE(map.setTile(0, 0, 1).ok());
    CHECK_FALSE(map.setTiles(std::vector<CellTile>{{{0, 0}, 2}, {{1, 0}, 8}}).ok());
    CHECK(map.getTile(0, 0) == 1);

    REQUIRE(map.setTiles(std::vector<CellTile>{{{0, 0}, -1}, {{40, -40}, 3}, {{1, 5}, 2}}).ok());
    CHECK(map.getTile(0, 0) == -1);
    CHECK(map.getTile(40, -40) == 3);
    CHECK(map.usedArea() == CellArea{{1, -40}, {40, 5}});

    map.restoreTiles(std::vector<CellTile>{{{0, 0}, 8}});
    CHECK(map.getTile(0, 0) == 8);
    REQUIRE(map.setTiles(std::vector<CellTile>{{{0, 0}, -1}, {{40, -40}, -1}, {{1, 5}, -1}}).ok());
    CHECK_FALSE(map.usedArea());
}

TEST_CASE("background, main, and foreground layers draw in order") {
    Tiles tiles;
    GameObject* level = tiles.world->scene().createObject("Level");
    // Created in another order than they are drawn in.
    const auto addLayer = [&](const char* name, int order, const char* renderLayer, int tile) {
        auto* map = tiles.world->scene().createObject(name, level)->addComponent<Tilemap>();
        map->setTileset(tiles.tileset());
        map->setRenderLayer(renderLayer);
        map->setOrder(order);
        REQUIRE(map->setTile(0, 0, tile).ok());
        return map;
    };
    Tilemap* foreground = addLayer("Foreground", 0, "front", 7);
    Tilemap* background = addLayer("Background", -1, "default", 5);
    addLayer("Main", 0, "default", 6);
    auto* camera = tiles.world->scene().createObject("Camera")->addComponent<dalmatian::Camera>();
    REQUIRE(camera);

    const auto drawnTiles = [&] {
        tiles.frame();
        const auto& bytes = tiles.gpu.passes().at(0).vertices;
        std::vector<dalmatian::SpriteInstance> sprites(bytes.size() / sizeof(dalmatian::SpriteInstance));
        std::memcpy(sprites.data(), bytes.data(), bytes.size());
        std::vector<int> numbers;
        for (const auto& sprite : sprites) {
            const Vec2 pixel = Tiles::pixelOf(*background, sprite);
            numbers.push_back(static_cast<int>(pixel.x / 16 + 0.5f) + 4 * static_cast<int>(pixel.y / 16 + 0.5f));
        }
        return numbers;
    };
    CHECK(drawnTiles() == std::vector<int>{5, 6, 7});

    // The editor can hide a layer while another one is painted.
    foreground->setOpacity(0.0f);
    CHECK(drawnTiles() == std::vector<int>{5, 6});
    foreground->setOpacity(0.5f);
    CHECK(drawnTiles() == std::vector<int>{5, 6, 7});
}
