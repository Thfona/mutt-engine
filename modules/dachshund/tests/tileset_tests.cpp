#include "tile_fixture.h"

using namespace mutt;
using namespace mutt::dachshund;
using namespace mutt::dachshund::test;

TEST_CASE("tiles are numbered from the top left") {
    Tiles tiles;
    const auto tileset = tiles.tileset();
    REQUIRE(tileset);
    CHECK(tileset->tileCount() == 8);
    CHECK(tileset->region(0) == Rect{0, 0, 16, 16});
    CHECK(tileset->region(3) == Rect{48, 0, 16, 16});
    CHECK(tileset->region(4) == Rect{0, 16, 16, 16});
    CHECK(tileset->region(8) == Rect{});
    CHECK(tileset->tile(1).collision == Tile::Collision::Full);
    CHECK(tileset->tile(2).collision == Tile::Collision::Polygon);
    CHECK(tileset->tile(2).polygon.size() == 3);
    CHECK(tileset->tile(4).collision == Tile::Collision::None);
    CHECK(tileset->tile(100).collision == Tile::Collision::None);
}

TEST_CASE("margin and spacing are left out of the tiles") {
    Tiles tiles;
    // Three columns of 16 pixels with 2 between them and 1 around: 1 + 16 + 2 + 16 + 2 + 16 + 1.
    tiles.writeImage("spaced.png", 54, 18);
    tiles.write("spaced.tileset", R"({"format": "mutt.tileset", "version": 1, "texture": {"path": "res://spaced.png"},
        "tileSize": [16, 16], "margin": 1, "spacing": 2})");
    const auto tileset = tiles.tileset("spaced.tileset");
    REQUIRE(tileset);
    CHECK(tileset->tileCount() == 3);
    CHECK(tileset->region(0) == Rect{1, 1, 16, 16});
    CHECK(tileset->region(2) == Rect{37, 1, 16, 16});
}

TEST_CASE("mistakes in a tileset are reported with their place") {
    const auto [entries, message] = GENERATE(table<std::string, std::string>({
        {R"("tileSize": [16, 16])", "no \"texture\""},
        {R"("texture": {"path": "res://tiles.png"})", "tileSize must be two whole numbers"},
        {R"("texture": {"path": "res://tiles.png"}, "tileSize": [0, 16])", "the width in tileSize"},
        {R"("texture": {"path": "res://tiles.png"}, "tileSize": [100, 100])", "smaller than one tile"},
        {R"("texture": {"path": "res://tiles.png"}, "tileSize": [16, 16], "spacing": -1)", "spacing must be"},
        {R"("texture": {"path": "res://tiles.png"}, "tileSize": [16, 16], "tiles": {"x": {}})", "\"x\" in tiles"},
        {R"("texture": {"path": "res://tiles.png"}, "tileSize": [16, 16], "tiles": {"1": {"solid": true}})",
         "tile 1: unknown entry \"solid\""},
        {R"("texture": {"path": "res://tiles.png"}, "tileSize": [16, 16], "tiles": {"1": {"collision": "half"}})",
         "not \"half\""},
        {R"("texture": {"path": "res://tiles.png"}, "tileSize": [16, 16],
            "tiles": {"1": {"collision": [[0, 0], [16, 0]]}})",
         "3 to 8 points"},
        {R"("texture": {"path": "res://tiles.png"}, "tileSize": [16, 16],
            "tiles": {"1": {"collision": [[0, 0], [17, 0], [0, 16]]}})",
         "inside the tile"},
    }));
    Tiles tiles;
    tiles.write("bad.tileset", R"({"format": "mutt.tileset", "version": 1, )" + entries + "}");
    CHECK_FALSE(tiles.tileset("bad.tileset"));
    REQUIRE(tiles.log->errorCount() == 1);
    std::string text;
    for (const auto& entry : tiles.log->messages()) {
        text += entry.text;
    }
    CHECK_THAT(text, ContainsSubstring(message));
}

TEST_CASE("a tileset whose image is missing keeps its collision") {
    Tiles tiles;
    tiles.write("lost.tileset", R"({"format": "mutt.tileset", "version": 1, "texture": {"path": "res://gone.png"},
        "tileSize": [16, 16], "tiles": {"5": {"collision": "full"}}})");
    const auto tileset = tiles.tileset("lost.tileset");
    REQUIRE(tileset);
    CHECK_FALSE(tileset->tileCount());
    CHECK(tileset->tile(5).collision == Tile::Collision::Full);
    CHECK(tileset->region(5) == Rect{0, 0, 32, 32});  // the whole placeholder
}
