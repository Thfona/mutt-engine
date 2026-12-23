#include "mutt/collie/serialize.h"
#include "tile_fixture.h"

using namespace mutt;
using namespace mutt::dachshund;
using namespace mutt::dachshund::test;

TEST_CASE("cells are changed and read at any position") {
    Tiles tiles;
    Tilemap& map = tiles.map();
    CHECK(map.getTile(0, 0) == -1);
    for (const auto& [x, y, tile] : {std::tuple{0, 0, 1}, {31, 31, 2}, {32, 0, 3}, {-1, -1, 4}, {-1000000, 5, 5}}) {
        REQUIRE(map.setTile(x, y, tile).ok());
        CHECK(map.getTile(x, y) == tile);
    }
    CHECK(map.getTile(1, 0) == -1);
    REQUIRE(map.setTile(0, 0, -1).ok());
    CHECK(map.getTile(0, 0) == -1);
}

TEST_CASE("a tile that does not exist is refused") {
    Tiles tiles;
    Tilemap& map = tiles.map();
    CHECK_FALSE(map.setTile(0, 0, 8).ok());
    CHECK_FALSE(map.setTile(0, 0, -2).ok());
    CHECK(map.getTile(0, 0) == -1);
}

TEST_CASE("the size of a cell comes from the tileset unless it is given") {
    Tiles tiles;
    Tilemap& map = tiles.map({10, 0});
    CHECK(map.usedCellSize() == Vec2{1, 1});
    CHECK(map.worldToCell({12.5f, -0.5f}) == std::tuple{2, -1});
    REQUIRE(map.setCellSize(Vec2{2, 0.5f}).ok());
    CHECK(map.worldToCell({12.5f, -0.6f}) == std::tuple{1, -2});
    map.transform().setScale({2, 2});
    CHECK(map.worldToCell({15, 0}) == std::tuple{1, 0});
    CHECK_FALSE(map.setCellSize(Vec2{0, 1}).ok());
}

TEST_CASE("cells survive a round trip, and empty chunks are left out") {
    Tiles tiles;
    Tilemap& map = tiles.map();
    REQUIRE(map.setTile(0, 0, 1).ok());
    REQUIRE(map.setTile(1, 1, 2).ok());
    REQUIRE(map.setTile(-1, 40, 3).ok());
    REQUIRE(map.setTile(100, 100, 3).ok());
    REQUIRE(map.setTile(100, 100, -1).ok());
    const auto saved = map.cells();
    REQUIRE(saved);
    const collie::Object& object = *saved->asObject();
    REQUIRE(object.size() == 2);
    const collie::Array& chunk = *object.find("0,0")->asArray();
    CHECK(chunk.size() == 1024);
    CHECK(chunk[0] == collie::Value(1));
    CHECK(chunk[33] == collie::Value(2));  // rows from the bottom up
    CHECK(chunk[1] == collie::Value(-1));
    CHECK(object.contains("-1,1"));

    Tilemap& copy = tiles.map();
    REQUIRE(copy.setCells(saved).ok());
    CHECK(copy.getTile(1, 1) == 2);
    CHECK(copy.getTile(-1, 40) == 3);
    CHECK(*copy.cells() == *saved);
    REQUIRE(copy.setCells(nullptr).ok());
    CHECK(copy.cells() == nullptr);
}

TEST_CASE("cells with mistakes are refused and change nothing") {
    const std::string text = GENERATE(R"([])", R"({"0": []})", R"({"0,0,0": []})", R"({"0,0": [1, 2]})", R"({"99999999999,0": []})");
    Tiles tiles;
    Tilemap& map = tiles.map();
    REQUIRE(map.setTile(3, 3, 1).ok());
    const auto value = std::make_shared<const collie::Value>(*collie::parse(text));
    CHECK_FALSE(map.setCells(value).ok());
    CHECK(map.getTile(3, 3) == 1);
}

TEST_CASE("only tiles in view are drawn, with one call for each map") {
    Tiles tiles;
    Tilemap& map = tiles.map();
    for (int x = 0; x < 200; ++x) {
        REQUIRE(map.setTile(x, 0, 1).ok());
    }
    tiles.world->scene().createObject("Camera")->addComponent<dalmatian::Camera>();
    tiles.frame();
    REQUIRE(tiles.gpu.passes().size() == 1);
    const auto& pass = tiles.gpu.passes()[0];
    // The camera shows 10 units, and chunks of 32 tiles are drawn as a whole.
    CHECK(pass.vertices.size() == 32 * sizeof(dalmatian::SpriteInstance));
    CHECK(pass.draws.size() == 1);
}

TEST_CASE("a changed tile is drawn in the next frame") {
    Tiles tiles;
    Tilemap& map = tiles.map();
    REQUIRE(map.setTile(0, 0, 1).ok());
    tiles.world->scene().createObject("Camera")->addComponent<dalmatian::Camera>();
    const auto drawn = [&] {
        tiles.frame();
        std::vector<dalmatian::SpriteInstance> sprites(tiles.gpu.passes().at(0).vertices.size() /
                                                       sizeof(dalmatian::SpriteInstance));
        std::memcpy(sprites.data(), tiles.gpu.passes()[0].vertices.data(), tiles.gpu.passes()[0].vertices.size());
        return sprites;
    };
    REQUIRE(drawn().size() == 1);
    CHECK(tiles.pixelOf(map, drawn()[0]) == Vec2{16, 0});
    CHECK(drawn()[0].position == Vec2{0, 0});
    REQUIRE(map.setTile(1, 2, 4).ok());
    const auto sprites = drawn();
    REQUIRE(sprites.size() == 2);
    CHECK(sprites[1].position == Vec2{1, 2});
    CHECK(tiles.pixelOf(map, sprites[1]) == Vec2{0, 16});
    map.transform().setPosition({1, 0});
    CHECK(drawn()[0].position == Vec2{1, 0});
}

TEST_CASE("two tilemaps share one tileset") {
    Tiles tiles;
    Tilemap& first = tiles.map();
    Tilemap& second = tiles.map();
    CHECK(first.tileset().get() == second.tileset().get());
    CHECK(tiles.gpu.textureCount() == 1);
    REQUIRE(first.setTile(0, 0, 1).ok());
    CHECK(second.getTile(0, 0) == -1);
}

TEST_CASE("maps draw in the order of their render layers") {
    Tiles tiles;
    Tilemap& front = tiles.map();
    Tilemap& back = tiles.map();
    REQUIRE(front.setTile(0, 0, 1).ok());
    REQUIRE(back.setTile(0, 0, 2).ok());
    front.setRenderLayer("front");
    tiles.world->scene().createObject("Camera")->addComponent<dalmatian::Camera>();
    tiles.frame();
    dalmatian::SpriteInstance sprites[2];
    REQUIRE(tiles.gpu.passes().at(0).vertices.size() == sizeof(sprites));
    std::memcpy(sprites, tiles.gpu.passes()[0].vertices.data(), sizeof(sprites));
    CHECK(tiles.pixelOf(back, sprites[0]) == Vec2{32, 0});
    CHECK(tiles.pixelOf(front, sprites[1]) == Vec2{16, 0});
}

TEST_CASE("a tilemap takes over a tileset and an image that were changed on disk") {
    Tiles tiles;
    Tilemap& map = tiles.map();
    REQUIRE(map.setTile(0, 0, 1).ok());
    REQUIRE(map.setTile(5, 0, 4).ok());
    tiles.world->scene().createObject("Camera")->addComponent<dalmatian::Camera>();
    const auto solid = [&] { return map.shapes().size(); };
    const auto drawn = [&] {
        tiles.frame();
        dalmatian::RenderList list;
        map.draw(Affine2{}, {-100, -100, 200, 200}, 0, list);
        REQUIRE(list.instances().size() == 2);
        return tiles.pixelOf(map, list.instances()[1]);
    };
    CHECK(solid() == 1);
    CHECK(drawn() == Vec2{0, 16});

    std::string text = plainTileset;
    text.replace(text.find(R"("4": {"collision": "none"})"), 26, R"("4": {"collision": "full"})");
    tiles.write("plain.tileset", text);
    tiles.run(Phase::Input);
    CHECK(solid() == 2);

    // With twice the width, tile 4 is in the first row.
    tiles.writeImage("tiles.png", 128, 32);
    tiles.run(Phase::Input);
    CHECK(map.tileset()->tileCount() == 16);
    CHECK(drawn() == Vec2{64, 0});
}
