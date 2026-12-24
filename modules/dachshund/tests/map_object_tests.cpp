#include "mutt/dachshund/map_object.h"

#include "tile_fixture.h"

using namespace mutt;
using namespace mutt::dachshund;
using namespace mutt::dachshund::test;

TEST_CASE("a map object gives scripts each value in its own type") {
    Tiles tiles;
    GameObject* chest = tiles.world->scene().createObject("Chest");
    auto& object = *chest->addComponent<MapObject>();
    object.properties = {{.name = "text", .text = "gold"}, {.name = "whole", .number = 5.0},
                         {.name = "part", .number = 0.5},  {.name = "flag", .flag = false},
                         {.name = "color", .color = Color{1, 0, 0, 1}}, {.name = "key", .object = chest->handle()},
                         {.name = "nothing"}};
    CHECK(object.get("text") == collie::Var(std::string("gold")));
    CHECK(object.get("whole") == collie::Var(std::int64_t{5}));
    CHECK(object.get("part") == collie::Var(0.5));
    CHECK(object.get("flag") == collie::Var(false));
    CHECK(object.get("color") == collie::Var(Color{1, 0, 0, 1}));
    CHECK(object.get("key") == collie::Var(collie::ObjectRef{chest->handle().index, chest->handle().generation}));
    CHECK(object.get("nothing").isNull());
    CHECK(object.get("other").isNull());
}

TEST_CASE("a solid tilemap also blocks with tiles that have no collision") {
    Tiles tiles;
    Tilemap& map = tiles.map();
    REQUIRE(map.setTile(0, 0, 0).ok());
    CHECK(map.shapes().empty());
    map.setSolid(true);
    REQUIRE(map.shapes().size() == 1);
    REQUIRE(map.setTile(1, 0, 0, TileOrientation{true, 90}).ok());
    CHECK(map.shapes().size() == 1);  // both are one outline
    // The shape of a slope stays, and does not become a whole cell.
    REQUIRE(map.setTile(5, 0, 2).ok());
    CHECK(map.shapes().size() == 2);
    map.setSolid(false);
    CHECK(map.shapes().size() == 1);
    REQUIRE(map.setTile(5, 0, -1).ok());
    CHECK(map.shapes().empty());
}

TEST_CASE("dimming a tilemap does not change its opacity") {
    Tiles tiles;
    Tilemap& map = tiles.map();
    REQUIRE(map.setTile(0, 0, 1).ok());
    map.setOpacity(0.5f);
    map.setDimming(0.5f);
    dalmatian::RenderList list;
    map.draw(tiles.renderer(), Affine2{}, {-10, -10, 20, 20}, {}, list);
    REQUIRE(list.instances().size() == 1);
    CHECK(map.opacity() == 0.5f);
    map.setDimming(0.0f);
    dalmatian::RenderList hidden;
    map.draw(tiles.renderer(), Affine2{}, {-10, -10, 20, 20}, {}, hidden);
    CHECK(hidden.instances().empty());
    CHECK(map.opacity() == 0.5f);
}
