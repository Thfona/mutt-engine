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

TEST_CASE("a tileset made of others numbers their tiles in one row") {
    Tiles tiles;
    const auto all = tiles.combined();
    REQUIRE(all);
    CHECK(all->isCombined());
    CHECK(all->tileSize() == dalmatian::PixelSize{16, 16});
    CHECK(all->tileCount() == 164);
    CHECK(all->tile(1).collision == Tile::Collision::Full);
    CHECK(all->tile(101).collision == Tile::Collision::Full);
    CHECK(all->tile(102).collision == Tile::Collision::None);
    CHECK(all->region(5) == Rect{16, 16, 16, 16});
    CHECK(all->region(105) == Rect{80, 0, 16, 16});
    CHECK(all->region(50).width == 0);
    CHECK(all->contains(7));
    CHECK_FALSE(all->contains(8));
    CHECK_FALSE(all->contains(-1));
}

TEST_CASE("mistakes in a tileset made of others are reported") {
    const auto [parts, message] = GENERATE(table<std::string, std::string>({
        {R"([])", "at least one"},
        {R"([{"first": 0}])", "\"tileset\""},
        {R"([{"first": -1, "tileset": {"path": "res://plain.tileset"}}])", "first"},
        {R"([{"first": 0, "tileset": {"path": "res://plain.tileset"}}, {"first": 0, "tileset": {"path": "res://plain.tileset"}}])",
         "same"},
        {R"([{"first": 0, "tileset": {"path": "res://all.tileset"}}])", "made of other"},
        {R"([{"first": 0, "tileset": {"path": "res://plain.tileset"}}, {"first": 9, "tileset": {"path": "res://small.tileset"}}])",
         "another size"},
        {R"([{"first": 0, "tileset": {"path": "res://plain.tileset"}}], "tileSize": [16, 16])", "tileSize"},
    }));
    Tiles tiles;
    REQUIRE(tiles.combined());
    tiles.write("small.tileset", R"({"format": "mutt.tileset", "version": 1, "texture": {"path": "res://tiles.png"},
        "tileSize": [8, 8]})");
    REQUIRE(tiles.log->errorCount() == 0);
    tiles.write("bad.tileset", R"({"format": "mutt.tileset", "version": 2, "tilesets": )" + parts + "}");
    CHECK_FALSE(tiles.tileset("bad.tileset"));
    REQUIRE(tiles.log->errorCount() == 1);
    std::string text;
    for (const auto& entry : tiles.log->messages()) {
        text += entry.text;
    }
    CHECK_THAT(text, ContainsSubstring(message));
}

TEST_CASE("a part of a tileset that is missing leaves the others in place") {
    Tiles tiles;
    tiles.write("all.tileset", R"({"format": "mutt.tileset", "version": 2, "tilesets": [
        {"first": 0, "tileset": {"path": "res://gone.tileset"}}, {"first": 10, "tileset": {"path": "res://plain.tileset"}}]})");
    const auto all = tiles.tileset("all.tileset");
    REQUIRE(all);
    CHECK_FALSE(all->tileCount());
    CHECK(all->tile(11).collision == Tile::Collision::Full);
    CHECK(all->region(1).width == 0);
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
