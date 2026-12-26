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
    CHECK(*object.find("0,0")->asString() == "1 32x-1 2 990x-1");  // rows from the bottom up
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
    const std::string text = GENERATE(R"([])", R"({"0": "1024x1"})", R"({"0,0,0": "1024x1"})", R"({"0,0": [1, 2]})",
                                      R"({"99999999999,0": "1024x1"})", R"({"0,0": "1023x1"})", R"({"0,0": "1025x1"})",
                                      R"({"0,0": "1000x1 24"})", R"({"0,0": "1024x-2"})", R"({"0,0": "0x1 1024x1"})",
                                      R"({"0,0": "1024x1x"})", R"({"0,0": "1024x1r45"})", R"({"0,0": "1024x1r"})",
                                      R"({"0,0": "1024x1r90f"})", R"({"0,0": "1024x-1f"})", R"({"0,0": "1024x16777216"})", R"({"0,0": "-5x1 1024x1"})", R"({"0,0": "99999999999x1"})",
                                      R"({"0,0": ""})", R"({"0,0": "1x"})");
    Tiles tiles;
    Tilemap& map = tiles.map();
    REQUIRE(map.setTile(3, 3, 1).ok());
    const auto value = std::make_shared<const collie::Value>(*collie::parse(text));
    CHECK_FALSE(map.setCells(value).ok());
    CHECK(map.getTile(3, 3) == 1);
}

TEST_CASE("a tile in each orientation is drawn, and survives a round trip") {
    Tiles tiles;
    Tilemap& map = tiles.map();
    struct Expected {
        TileOrientation orientation;
        const char* mark;
        Vec2 topLeft;     // where these corners of the image are in the cell
        Vec2 bottomLeft;
    };
    const std::vector<Expected> all{{{false, 0}, "", {0, 1}, {0, 0}},       {{true, 0}, "f", {1, 1}, {1, 0}},
                                    {{false, 90}, "r90", {0, 0}, {1, 0}},   {{true, 90}, "fr90", {0, 1}, {1, 1}},
                                    {{false, 180}, "r180", {1, 0}, {1, 1}}, {{true, 180}, "fr180", {0, 0}, {0, 1}},
                                    {{false, 270}, "r270", {1, 1}, {0, 1}}, {{true, 270}, "fr270", {1, 0}, {0, 0}}};
    std::string text;
    for (int x = 0; x < 8; ++x) {
        const auto& [orientation, mark, topLeft, bottomLeft] = all[static_cast<std::size_t>(x)];
        REQUIRE(map.setTile(x, 0, 5, orientation).ok());
        CHECK(map.getTile(x, 0) == 5);
        CHECK(map.getTileOrientation(x, 0) == orientation);
        text += std::format("5{} ", mark);
    }
    CHECK_FALSE(map.getTileOrientation(8, 0));
    CHECK(*map.cells()->asObject()->find("0,0")->asString() == text + "1016x-1");
    Tilemap& copy = tiles.map({0, 5});
    REQUIRE(copy.setCells(map.cells()).ok());
    CHECK(*copy.cells() == *map.cells());

    dalmatian::RenderList list;
    tiles.frame();
    copy.draw(tiles.renderer(), Affine2{}, {-100, -100, 200, 200}, {}, list);
    REQUIRE(list.instances().size() == 8);
    for (std::size_t x = 0; x < 8; ++x) {
        CAPTURE(x);
        const dalmatian::SpriteInstance& sprite = list.instances()[x];
        // The left side of the instance shows the right side of the image if it is mirrored.
        const bool mirrored = sprite.left > sprite.right;
        CHECK(mirrored == all[x].orientation.flipX);
        const Vec2 low = sprite.position + (mirrored ? sprite.xAxis : Vec2{}) - Vec2{static_cast<float>(x), 0};
        CHECK(length(low - all[x].bottomLeft) < 1e-5f);
        CHECK(length(low + sprite.yAxis - all[x].topLeft) < 1e-5f);
    }
}

TEST_CASE("only right angles are accepted, and only square tiles lie on their side") {
    Tiles tiles;
    Tilemap& map = tiles.map();
    CHECK_FALSE(map.setTile(0, 0, 1, TileOrientation{false, 45}).ok());
    CHECK_FALSE(map.setTile(0, 0, 1, TileOrientation{false, 360}).ok());
    CHECK(map.getTile(0, 0) == -1);
    tiles.write("wide.tileset", R"({"format": "mutt.tileset", "version": 1, "texture": {"path": "res://tiles.png"},
        "tileSize": [32, 16]})");
    map.setTileset(tiles.tileset("wide.tileset"));
    CHECK(map.setTile(0, 0, 1, TileOrientation{true, 180}).ok());
    CHECK_FALSE(map.setTile(0, 0, 1, TileOrientation{false, 90}).ok());
}

TEST_CASE("a map uses the images and the properties of a combined tileset") {
    Tiles tiles;
    Tilemap& map = tiles.map();
    map.setTileset(tiles.combined());
    for (const auto& [x, tile] : {std::pair{0, 1}, std::pair{1, 101}, std::pair{2, 5}, std::pair{3, 105}}) {
        REQUIRE(map.setTile(x, 0, tile).ok());
    }
    CHECK_FALSE(map.setTile(9, 0, 50).ok());
    CHECK_FALSE(map.setTile(9, 0, 164).ok());
    CHECK(map.findTiles("kind", std::string("door")) == std::vector<Cell>{{3, 0}});
    CHECK(map.getTileProperty(3, 0, "kind") == collie::Var(std::string("door")));

    tiles.world->scene().createObject("Camera")->addComponent<dalmatian::Camera>();
    tiles.frame();
    // One call for each image.
    REQUIRE(tiles.gpu.passes().at(0).draws.size() == 2);
    CHECK(tiles.gpu.passes()[0].draws[0].count == 2);
    CHECK(tiles.gpu.passes()[0].draws[1].count == 2);

    // A part that changes on disk is taken over.
    tiles.write("other.tileset", R"({"format": "mutt.tileset", "version": 1, "texture": {"path": "res://large.png"},
        "tileSize": [16, 16], "tiles": {"1": {"properties": {"kind": "door"}}}})");
    tiles.run(Phase::Input);
    CHECK(map.findTiles("kind", std::string("door")) == std::vector<Cell>{{1, 0}});
    // If it no longer fits, the map stays as it was, and can still be drawn.
    tiles.write("other.tileset", R"({"format": "mutt.tileset", "version": 1, "texture": {"path": "res://large.png"},
        "tileSize": [8, 8]})");
    tiles.run(Phase::Input);
    tiles.frame();
    CHECK(tiles.log->errorCount() > 0);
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
    const std::size_t textures = tiles.gpu.textureCount();
    Tilemap& second = tiles.map();
    CHECK(first.tileset().get() == second.tileset().get());
    CHECK(tiles.gpu.textureCount() == textures);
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

TEST_CASE("in a layer that is sorted by height, a character walks between the rows of a tilemap") {
    Tiles tiles;
    auto& rendering = *tiles.world->service<dalmatian::RenderingService>();
    dalmatian::RenderingSettings settings = rendering.settings();
    settings.verticalLayers = {"default"};
    rendering.setSettings(settings);
    Tilemap& map = tiles.map();
    for (int y = 0; y < 3; ++y) {
        REQUIRE(map.setTile(0, y, 1).ok());
        REQUIRE(map.setTile(40, y, 1).ok());  // in another chunk
    }
    auto& character = *tiles.world->scene().createObject("Character");
    auto* sprite = character.addComponent<dalmatian::SpriteRenderer>();
    sprite->setSprite(tiles.assets->load<dalmatian::Texture>("res://tiles.png"));
    sprite->setRegion(Rect{0, 0, 8, 8});  // half the size of a tile
    tiles.world->scene().createObject("Camera")->addComponent<dalmatian::Camera>()->setHeight(100);
    // How many tiles are drawn before the character.
    const auto behind = [&](float y) {
        character.transform().setPosition({0.5f, y});
        tiles.frame();
        const auto& bytes = tiles.gpu.passes().at(0).vertices;
        std::vector<dalmatian::SpriteInstance> sprites(bytes.size() / sizeof(dalmatian::SpriteInstance));
        std::memcpy(sprites.data(), bytes.data(), bytes.size());
        REQUIRE(sprites.size() == 7);
        return std::ranges::find(sprites, 0.5f, [](const auto& item) { return item.xAxis.x; }) - sprites.begin();
    };
    CHECK(behind(2.5f) == 0);
    CHECK(behind(1.5f) == 2);
    CHECK(behind(0.5f) == 4);
    CHECK(behind(-0.5f) == 6);
    map.setSortOffset({0, -1});
    CHECK(behind(1.5f) == 0);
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
        map.draw(tiles.renderer(), Affine2{}, {-100, -100, 200, 200}, {}, list);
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

TEST_CASE("a scene from version 1 loads, and is saved as version 2 with the same tiles") {
    Tiles tiles;
    std::string list = "1, 3";
    for (int i = 2; i < 1024; ++i) {
        list += ", -1";
    }
    const std::string cells = R"({"0,0": [)" + list + "]}";
    tiles.write("map.prefab", R"({"format": "mutt.prefab", "version": 1, "objects": [{"id": "0000000000000001",
        "components": [{"id": "0000000000000002", "type": "Tilemap", "properties": {
          "tileset": {"path": "res://plain.tileset"}, "cells": )" + cells + "}}]}]}");
    const std::string text = R"({"format": "mutt.scene", "version": 1, "objects": [
        {"id": "0000000000000003", "name": "Map", "components": [{"id": "0000000000000004", "type": "Tilemap",
          "properties": {"cells": )" + cells + R"(}}]},
        {"id": "0000000000000005", "name": "Instance", "prefab": {"asset": {"path": "res://map.prefab"}}},
        {"id": "0000000000000006", "name": "Changed", "prefab": {"asset": {"path": "res://map.prefab"}, "overrides": [
          {"target": [], "component": "0000000000000002", "property": "cells", "value": )" + cells + "}]}}]}";
    corgi::World world(tiles.registry, *tiles.assets, corgi::WorldMode::Edit);
    for (corgi::Module* item : std::vector<corgi::Module*>{&tiles.core, &tiles.rendering, &tiles.physics, &tiles.module}) {
        item->addSystems(world);
    }

    const auto loaded = world.loadSceneText(text, "res://old.scene");

    INFO((loaded.ok() ? "" : loaded.error().text()));
    REQUIRE(loaded.ok());
    for (const char* name : {"Map", "Instance", "Changed"}) {
        INFO(name);
        CHECK(world.scene().find(name)->getComponent<Tilemap>()->getTile(1, 0) == 3);
    }
    const auto saved = corgi::writeScene(world.scene());
    REQUIRE(saved.ok());
    CHECK(saved->find("\"version\": 2") != std::string::npos);
    CHECK(saved->find("1 3 1022x-1") != std::string::npos);
    REQUIRE(world.loadSceneText(*saved, "res://new.scene").ok());
    CHECK(*corgi::writeScene(world.scene()) == *saved);
}

TEST_CASE("tiles have properties that scripts can read and search for") {
    Tiles tiles;
    tiles.write("lava.tileset", R"({"format": "mutt.tileset", "version": 1, "texture": {"path": "res://tiles.png"},
        "tileSize": [16, 16], "tiles": {"1": {"properties": {"damage": 5, "surface": "lava", "deadly": true}},
          "2": {"collision": "full", "properties": {"surface": "lava"}}, "3": {"properties": {"surface": "ice"}}}})");
    Tilemap& map = tiles.map();
    map.setTileset(tiles.tileset("lava.tileset"));
    REQUIRE(map.setTile(40, 2, 1).ok());
    REQUIRE(map.setTile(-3, 2, 2).ok());
    REQUIRE(map.setTile(5, 0, 2).ok());
    REQUIRE(map.setTile(6, 0, 3).ok());
    CHECK(map.getTileProperty(40, 2, "damage") == collie::Var(std::int64_t{5}));
    CHECK(map.getTileProperty(40, 2, "surface") == collie::Var(std::string("lava")));
    CHECK(map.getTileProperty(40, 2, "deadly") == collie::Var(true));
    CHECK(map.getTileProperty(40, 2, "other").isNull());
    CHECK(map.getTileProperty(0, 0, "damage").isNull());
    CHECK(map.findTiles("surface", std::string("lava")) == std::vector<Cell>{{5, 0}, {-3, 2}, {40, 2}});
    CHECK(map.findTiles("damage", 5.0) == std::vector<Cell>{{40, 2}});
    CHECK(map.findTiles("damage", std::int64_t{5}).size() == 1);
    CHECK(map.findTiles("damage", 6.0).empty());
}
