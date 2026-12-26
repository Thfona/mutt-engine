#include "mutt/shepherd/tiled_import.h"

#include <catch2/catch_approx.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <filesystem>
#include <format>

#include "headless_editor.h"
#include "mutt/boxer/collider.h"
#include "mutt/corgi/world.h"
#include "mutt/dachshund/map_object.h"
#include "mutt/dachshund/tilemap.h"
#include "mutt/dalmatian/sprite_renderer.h"
#include "mutt/shepherd/asset_commands.h"

using namespace mutt;
using namespace mutt::shepherd;
using namespace mutt::shepherd::test;
using Catch::Approx;
using dachshund::MapObject;
using dachshund::PlacedTile;
using dachshund::Tile;
using dachshund::Tilemap;
using Paths = std::vector<std::string>;

namespace {

// 4 by 2 tiles of 16 pixels.
std::string picture(std::byte color) {
    const dalmatian::Image image{{64, 32}, std::vector<std::byte>(std::size_t{64} * 32 * 4, color)};
    const auto png = dalmatian::encodePng(image);
    REQUIRE(png.ok());
    return {reinterpret_cast<const char*>(png->data()), png->size()};
}

const std::string ground = R"({"columns": 4, "image": "images\/ground.png", "imageheight": 32, "imagewidth": 64, "margin": 0,
  "name": "Ground", "spacing": 0, "tilecount": 8, "tiledversion": "1.11.0", "tileheight": 16, "tilewidth": 16,
  "type": "tileset", "version": "1.10", "tiles": [
    {"id": 1, "type": "wall", "properties": [{"name": "solid", "type": "bool", "value": true},
                                             {"name": "damage", "type": "int", "value": 3}]},
    {"id": 2, "objectgroup": {"type": "objectgroup", "draworder": "index", "objects": [
       {"id": 1, "x": 0, "y": 16, "width": 0, "height": 0, "rotation": 0, "visible": true,
        "polygon": [{"x": 0, "y": 0}, {"x": 16, "y": 0}, {"x": 16, "y": -16}]}]}},
    {"id": 3, "objectgroup": {"type": "objectgroup", "objects": [
       {"id": 1, "x": 0, "y": 0, "width": 16, "height": 16, "rotation": 0}]}},
    {"id": 4, "objectgroup": {"type": "objectgroup", "objects": [
       {"id": 1, "x": 0, "y": 8, "width": 16, "height": 8, "rotation": 0}]}}]})";

// A map of 3 by 2 tiles. The first row is the upper one.
std::string layer(int id, const std::string& name, const std::string& data, const std::string& more = "") {
    return std::format(R"({{"id": {}, "name": "{}", "type": "tilelayer", "width": 3, "height": 2, "x": 0, "y": 0,
        "data": {}{}}})", id, name, data, more);
}
std::string objects(int id, const std::string& name, const std::string& list, const std::string& more = "") {
    return std::format(R"({{"id": {}, "name": "{}", "type": "objectgroup", "draworder": "topdown", "x": 0, "y": 0, "objects": [{}]{}}})", id, name, list, more);
}
std::string mapOf(const std::string& layers, const std::string& more = "",
                  const std::string& tilesets = R"({"firstgid": 1, "source": "ground.tsj"})") {
    return std::format(R"({{"type": "map", "version": "1.10", "tiledversion": "1.11.0", "orientation": "orthogonal",
        "renderorder": "right-down", "infinite": false, "width": 3, "height": 2, "tilewidth": 16, "tileheight": 16,
        "layers": [{}], "tilesets": [{}]{}}})", layers, tilesets, more);
}
// The second tileset is in the map itself.
const std::string twoTilesets = R"({"firstgid": 1, "source": "ground.tsj"},
    {"firstgid": 9, "name": "Trees", "columns": 4, "image": "images\/trees.png", "imagewidth": 64, "imageheight": 32,
     "margin": 0, "spacing": 0, "tilecount": 8, "tilewidth": 16, "tileheight": 16})";
std::string object(int id, const std::string& name, const std::string& more) {
    return std::format(R"({{"id": {}, "name": "{}", "type": "", "rotation": 0, "visible": true, {}}})", id, name, more);
}
constexpr const char* empty = "[0, 0, 0, 0, 0, 0]";

// A project, and a folder beside it with the files of Tiled.
struct TiledProject : HeadlessEditor {
    explicit TiledProject(std::map<std::string, std::string> files = {})
        : HeadlessEditor({.files = [&] {
              files.emplace("square.png", whiteSquare());
              return std::move(files);
          }()}),
          outside_(std::filesystem::temp_directory_path() / ("mutt-tiled-" + Id64::random().toString())) {
        std::filesystem::create_directories(outside_ / "images");
        write("images/ground.png", picture(std::byte{255}));
        write("images/trees.png", picture(std::byte{128}));
        write("ground.tsj", ground);
    }
    ~TiledProject() {
        std::error_code ignored;
        std::filesystem::remove_all(outside_, ignored);
    }
    std::string path(const std::string& name) const { return (outside_ / name).generic_string(); }
    const newfoundland::FileSystem& files() { return engine.platform().files(); }
    void write(const std::string& name, const std::string& text) {
        REQUIRE(files().writeAtomic(path(name), std::string_view(text)).ok());
    }
    std::string full(const std::string& name) { return newfoundland::joinPath(engine.projectFolder(), name); }
    std::string read(const std::string& name) { return files().readText(full(name)).value(); }
    bool has(const std::string& name) { return files().isFile(full(name)); }

    Result<TiledPlan> plan(const std::string& map) {
        write("level.tmj", map);
        return planTiledImport(document, path("level.tmj"), "res://level.prefab");
    }
    TiledPlan import(const std::string& map) {
        auto planned = plan(map);
        INFO((planned.ok() ? "" : planned.error().text()));
        REQUIRE(planned.ok());
        const auto result = importTiledMap(document, *planned);
        INFO((result.ok() ? "" : result.error().text()));
        REQUIRE(result.ok());
        return std::move(planned).value();
    }
    // Puts the map into the scene.
    void place() {
        CommandScope edit(document, "Place");
        edit.createInstance("res://level.prefab", {}, {});
        REQUIRE(edit.commit().ok());
    }
    template <class T>
    T& get(const char* name) {
        T* component = find(name).getComponent<T>();
        INFO(name);
        REQUIRE(component);
        return *component;
    }
    Vec2 positionOf(const char* name) { return find(name).transform().worldPosition(); }
    void checkLog() {
        for (const auto& message : engine.log().messages()) {
            if (message.severity >= beagle::Severity::Warning) {
                FAIL_CHECK(message.text);
            }
        }
    }

private:
    std::filesystem::path outside_;
};

}  // namespace

TEST_CASE("a map with several layers, tilesets, and flipped tiles is imported with everything in its place") {
    TiledProject project;
    // 0x80000000 mirrors, 0x40000000 turns upside down, and 0x20000000 swaps the sides.
    const std::string back = layer(1, "Back", std::format("[2, 0, 10, {}, {}, {}]", 0x80000003u, 0x40000003u, 0x20000003u));
    const std::string group = R"({"id": 2, "name": "Front", "type": "group", "opacity": 0.5, "visible": true,
        "offsetx": 32, "offsety": 16, "x": 0, "y": 0, "layers": [)" +
        layer(3, "Leaves", "[9, 0, 0, 0, 0, 0]", R"(, "opacity": 0.5, "offsetx": 0, "offsety": 0)") + "," +
        layer(4, "Hidden", "[1, 0, 0, 0, 0, 0]",
              R"(, "visible": false, "properties": [{"name": "solid", "type": "bool", "value": true}])") + "]}";
    const TiledPlan plan = project.import(mapOf(back + "," + group, "", twoTilesets));
    CHECK(plan.prefab == "res://level.prefab");
    CHECK(plan.warning.empty());
    CHECK(plan.changed.empty());
    for (const char* file : {"level.prefab", "level.tileset", "ground.tileset", "Trees.tileset", "ground.png", "trees.png"}) {
        CAPTURE(file);
        CHECK(project.has(file));
        CHECK(project.has(std::string(file) + ".meta"));
    }
    project.place();
    project.checkLog();

    Tilemap& tiles = project.get<Tilemap>("Back");
    REQUIRE(tiles.tileset());
    CHECK(tiles.tileset()->isCombined());
    // The upper row of the map is y = 1.
    CHECK(tiles.placedTile({0, 1}) == PlacedTile(1));
    CHECK(tiles.placedTile({1, 1}) == PlacedTile(-1));
    CHECK(tiles.placedTile({2, 1}) == PlacedTile(9));
    CHECK(tiles.placedTile({0, 0}) == PlacedTile(2, {true, 0}));
    CHECK(tiles.placedTile({1, 0}) == PlacedTile(2, {true, 180}));
    CHECK(tiles.placedTile({2, 0}) == PlacedTile(2, {true, 90}));
    CHECK(tiles.usedCellSize() == Vec2{0.5f, 0.5f});
    CHECK(tiles.order() == 0);
    CHECK(tiles.getTileProperty(0, 1, "damage") == collie::Var(std::int64_t{3}));
    CHECK(tiles.getTileProperty(0, 1, "kind") == collie::Var(std::string("wall")));

    const dachshund::Tileset& used = *tiles.tileset();
    CHECK(used.tile(1).collision == Tile::Collision::Full);
    CHECK(used.tile(2).polygon == std::vector<Vec2>{{0, 0}, {16, 0}, {16, 16}});
    CHECK(used.tile(3).collision == Tile::Collision::Full);
    CHECK(used.tile(4).polygon == std::vector<Vec2>{{0, 8}, {16, 8}, {16, 0}, {0, 0}});
    CHECK(used.tile(0).collision == Tile::Collision::None);

    Tilemap& leaves = project.get<Tilemap>("Leaves");
    CHECK(project.find("Leaves").parent() == &project.find("Front"));
    CHECK(project.positionOf("Leaves") == Vec2{1, -0.5f});
    CHECK(leaves.opacity() == Approx(0.25f));
    CHECK(leaves.order() == 1);
    CHECK(leaves.shapes().empty());
    // What cannot be seen is still solid.
    Tilemap& hidden = project.get<Tilemap>("Hidden");
    CHECK(hidden.opacity() == 0.0f);
    CHECK(hidden.shapes().size() == 1);

    // Everything is one step.
    REQUIRE(project.document.undo().ok());  // the instance
    REQUIRE(project.document.undo().ok());
    for (const char* file : {"level.prefab", "level.tileset", "ground.tileset", "ground.png"}) {
        CHECK_FALSE(project.has(file));
    }
}

TEST_CASE("tiles can be written as Base64, and a map without an end starts where it does in Tiled") {
    TiledProject project;
    SECTION("Base64") {
        // 1, 2, 3 above 4, 0, 0x80000005
        project.import(mapOf(layer(1, "Tiles", R"("AQAAAAIAAAADAAAABAAAAAAAAAAFAACA")", R"(, "encoding": "base64")")));
        project.place();
        Tilemap& tiles = project.get<Tilemap>("Tiles");
        CHECK(tiles.tileset().path() == "res://ground.tileset");
        CHECK_FALSE(project.has("level.tileset"));
        CHECK(tiles.placedTile({0, 1}) == PlacedTile(0));
        CHECK(tiles.placedTile({0, 0}) == PlacedTile(3));
        CHECK(tiles.placedTile({2, 0}) == PlacedTile(4, {true, 0}));
    }
    SECTION("an infinite map") {
        project.import(R"({"type": "map", "orientation": "orthogonal", "infinite": true, "width": 32, "height": 32,
            "tilewidth": 16, "tileheight": 16, "tilesets": [{"firstgid": 1, "source": "ground.tsj"}], "layers": [
              {"id": 1, "name": "Tiles", "type": "tilelayer", "startx": -2, "starty": -1, "width": 4, "height": 1,
               "chunks": [{"x": -2, "y": -1, "width": 2, "height": 1, "data": [1, 2]},
                          {"x": 40, "y": 0, "width": 2, "height": 1, "data": [3, 0]}]}]})");
        project.place();
        Tilemap& tiles = project.get<Tilemap>("Tiles");
        CHECK(tiles.getTile(-2, 0) == 0);
        CHECK(tiles.getTile(-1, 0) == 1);
        CHECK(tiles.getTile(40, -1) == 2);
    }
    project.checkLog();
}

TEST_CASE("objects of a map become places, areas, lines, and pictures with their properties") {
    TiledProject project;
    const std::string list =
        object(1, "Area", R"("x": 0, "y": 0, "width": 32, "height": 16, "properties": [
            {"name": "text", "type": "string", "value": "hello"}, {"name": "count", "type": "int", "value": 5},
            {"name": "part", "type": "float", "value": 0.5}, {"name": "open", "type": "bool", "value": true},
            {"name": "light", "type": "color", "value": "#80ff0000"}, {"name": "file", "type": "file", "value": ")" +
            project.full("square.png") + R"("}, {"name": "other", "type": "object", "value": 3},
            {"name": "nobody", "type": "object", "value": 0}])") + "," +
        object(2, "Turned", R"("x": 16, "y": 16, "width": 32, "height": 0)") + "," +
        object(3, "Point", R"("point": true, "x": 48, "y": 32, "width": 0, "height": 0)") + "," +
        object(4, "Path", R"("x": 16, "y": 16, "width": 0, "height": 0, "polyline": [{"x": 0, "y": 0}, {"x": 16, "y": -16}])") + "," +
        object(5, "Field", R"("x": 0, "y": 32, "width": 0, "height": 0, "polygon": [{"x": 0, "y": 0}, {"x": 16, "y": 0}, {"x": 0, "y": -16}])") + "," +
        object(6, "Picture", std::format(R"("gid": {}, "x": 16, "y": 32, "width": 32, "height": 16)", 0x80000006u)) + "," +
        object(7, "", R"("gid": 2, "x": 0, "y": 16, "width": 16, "height": 16)");
    std::string turned = list;
    const auto at = turned.find(R"("name": "Turned", "type": "", "rotation": 0)");
    turned.replace(at, 43, R"("name": "Turned", "type": "", "rotation": 90)");
    project.import(mapOf(layer(1, "Tiles", empty) + "," + objects(2, "Things", turned, R"(, "opacity": 0.5)")));
    project.place();
    project.checkLog();

    auto& area = project.get<MapObject>("Area");
    CHECK(area.size == Vec2{1, 0.5f});
    CHECK(project.positionOf("Area") == Vec2{0.5f, 0.75f});
    CHECK(area.get("text") == collie::Var(std::string("hello")));
    CHECK(area.get("count") == collie::Var(std::int64_t{5}));
    CHECK(area.get("part") == collie::Var(0.5));
    CHECK(area.get("open") == collie::Var(true));
    CHECK(area.get("light").get<Color>()->toString() == "#FF000080");
    CHECK(area.get("file") == collie::Var(std::string("res://square.png")));
    CHECK(area.get("other") == project.reference("Point"));
    CHECK(area.get("nobody").isNull());

    // It turns clockwise around its corner, so its middle is one unit below that.
    CHECK(length(project.positionOf("Turned") - Vec2{0.5f, 0.0f}) < 1e-5f);
    CHECK(project.find("Turned").transform().rotation() == Approx(-90.0f));
    CHECK(project.positionOf("Point") == Vec2{1.5f, 0});
    CHECK(project.get<MapObject>("Path").points == std::vector<Vec2>{{0, 0}, {0.5f, 0.5f}});
    CHECK_FALSE(project.get<MapObject>("Path").closed);
    CHECK(project.get<MapObject>("Field").closed);

    // The position of a tile in Tiled is its bottom left corner.
    auto& picture = project.get<dalmatian::SpriteRenderer>("Picture");
    CHECK(project.positionOf("Picture") == Vec2{1, 0.25f});
    CHECK(project.find("Picture").transform().scale() == Vec2{2, 1});
    CHECK(picture.region() == Rect{16, 16, 16, 16});
    CHECK(picture.flipX());
    CHECK(picture.tint().a == Approx(0.5f).margin(0.01));
    CHECK(picture.order() == 1);
    // It has what the tile has.
    CHECK(project.get<MapObject>("wall").kind == "wall");
    CHECK(project.get<MapObject>("wall").get("damage") == collie::Var(std::int64_t{3}));
}

TEST_CASE("an object that names a prefab becomes an instance with the values of its scripts") {
    TiledProject project({{"chest.lua", R"(local Chest = {}
        Chest.properties = { { "gold", 1 }, { "label", "none" } }
        return Chest)"},
        {"chest.prefab", R"({"format": "mutt.prefab", "version": 2, "objects": [{"id": "00000000000000a1", "name": "Chest",
            "components": [{"id": "00000000000000b1", "type": "Script", "properties": {"script": {"path": "res://chest.lua"}}}]}]})"}});
    const std::string list = object(1, "Treasure", R"("x": 0, "y": 0, "width": 16, "height": 16, "properties": [
        {"name": "prefab", "type": "string", "value": "res://chest.prefab"}, {"name": "gold", "type": "int", "value": 50},
        {"name": "label", "type": "int", "value": 5}, {"name": "extra", "type": "int", "value": 5}])");
    const TiledPlan plan = project.import(mapOf(objects(1, "Things", list), "", ""));
    CHECK(plan.warning.find("\"extra\"") != std::string::npos);
    CHECK(plan.warning.find("\"label\"") != std::string::npos);  // the script wants text
    CHECK(plan.warning.find("\"gold\"") == std::string::npos);
    project.place();
    project.checkLog();
    CHECK(project.positionOf("Treasure") == Vec2{0.25f, 0.75f});
    CHECK(project.text().find("gold") == std::string::npos);  // the scene changes nothing
    CHECK(project.read("level.prefab").find("properties.gold") != std::string::npos);
    REQUIRE(project.document.openPrefab("res://level.prefab").ok());
    CHECK(project.find("Treasure").prefab());

    // A prefab that is not there, or that would contain itself, is refused.
    const auto refused = [&](const std::string& prefab) {
        return project.plan(mapOf(objects(1, "Things", object(1, "A", std::format(
            R"("x": 0, "y": 0, "properties": [{{"name": "prefab", "type": "string", "value": "{}"}}])", prefab))), "", ""));
    };
    CHECK(refused("res://none.prefab").error().text().find("no prefab res://none.prefab") != std::string::npos);
    CHECK_FALSE(refused("res://level.prefab").ok());
}

TEST_CASE("importing a changed map again keeps the changes and references of a scene") {
    TiledProject project;
    const auto map = [](const char* tiles, int x) {
        return mapOf(layer(1, "Tiles", tiles) + "," +
                     objects(2, "Things", object(5, "Door", std::format(R"("x": {}, "y": 32, "point": true)", x))));
    };
    project.import(map("[1, 0, 0, 0, 0, 0]", 16));
    project.place();
    {
        CommandScope edit(project.document, "Change");
        edit.object(project.id("Tiles")).set("Tilemap.order", std::int64_t{7});
        const Id64 follower = edit.createObject("Follower").id();
        edit.object(follower).addComponent("Camera");
        edit.object(follower).set("Camera.follow", project.reference("Door"));
        REQUIRE(edit.commit().ok());
    }
    REQUIRE(project.document.saveAs("res://main.scene").ok());
    const std::string id = project.read("level.prefab.meta");

    const TiledPlan again = project.import(map("[2, 0, 0, 0, 0, 0]", 48));
    CHECK(again.changed.empty());
    CHECK(project.read("level.prefab.meta").substr(0, 100) == id.substr(0, 100));  // up to its ID and importer
    CHECK(project.document.history().nextUndo()->name == "Import level.prefab");
    CHECK(project.get<Tilemap>("Tiles").getTile(0, 1) == 1);
    CHECK(project.get<Tilemap>("Tiles").order() == 7);
    CHECK(project.positionOf("Door").x == 1.5f);
    const auto& type = *project.document.world().registry().findByName("Camera");
    const auto* camera = project.find("Follower").getComponent(type);
    CHECK(type.findProperty("follow")->get(collie::TypeInfo::pointer(*camera)) == project.reference("Door"));

    // Nothing changed, so there is no step to undo.
    const std::size_t steps = project.document.history().commandCount();
    project.import(map("[2, 0, 0, 0, 0, 0]", 48));
    CHECK(project.document.history().commandCount() == steps);
    REQUIRE(project.document.undo().ok());
    CHECK(project.get<Tilemap>("Tiles").getTile(0, 1) == 0);
    CHECK(mapOfPrefab(project.document, "res://level.prefab") == project.path("level.tmj"));
    CHECK(mapOfPrefab(project.document, "res://none.prefab").empty());
    project.checkLog();
}

TEST_CASE("files that someone changed since the import are named before they are replaced") {
    TiledProject project;
    const std::string map = mapOf(layer(1, "Tiles", "[1, 0, 0, 0, 0, 0]"));
    project.import(map);
    const std::string changed = project.read("ground.tileset") + "\n";
    REQUIRE(project.files().writeAtomic(project.full("ground.tileset"), std::string_view(changed)).ok());
    project.document.engine().assets().refresh();
    const auto plan = project.plan(map);
    REQUIRE(plan.ok());
    CHECK(plan->changed == Paths{"res://ground.tileset"});

    // Other ends of lines are no change.
    std::string windows = project.read("level.prefab");
    for (std::size_t at = 0; (at = windows.find('\n', at)) != std::string::npos; at += 2) {
        windows.insert(at, "\r");
    }
    REQUIRE(project.files().writeAtomic(project.full("level.prefab"), std::string_view(windows)).ok());
    CHECK(project.plan(map)->changed == Paths{"res://ground.tileset"});
}

TEST_CASE("a new version of an image outside of the project is copied again") {
    TiledProject project;
    const std::string map = mapOf(layer(1, "Tiles", "[1, 0, 0, 0, 0, 0]"));
    project.import(map);
    const std::string first = project.read("ground.png.meta");
    project.write("images/ground.png", picture(std::byte{7}));
    CHECK(project.import(map).changed.empty());
    const auto bytes = project.files().read(project.full("ground.png"));
    REQUIRE(bytes.ok());
    CHECK(std::string(reinterpret_cast<const char*>(bytes->data()), bytes->size()) == picture(std::byte{7}));
    CHECK(project.read("ground.png.meta").substr(0, 90) == first.substr(0, 90));
    REQUIRE(project.document.undo().ok());
    CHECK(project.read("ground.png.meta") == first);
    project.checkLog();
}

TEST_CASE("a second map uses the tilesets of the first") {
    TiledProject project;
    project.import(mapOf(layer(1, "Tiles", "[1, 0, 0, 0, 0, 0]")));
    REQUIRE(createFolder(project.document, "res://", "maps").ok());
    project.write("cave.tmj", mapOf(layer(1, "Tiles", "[2, 0, 0, 0, 0, 0]")));
    const auto plan = planTiledImport(project.document, project.path("cave.tmj"), "res://maps/cave.prefab");
    REQUIRE(plan.ok());
    CHECK(plan->changed.empty());
    REQUIRE(importTiledMap(project.document, *plan).ok());
    CHECK(project.has("maps/cave.prefab"));
    CHECK_FALSE(project.has("maps/ground.tileset"));
}

TEST_CASE("what the engine cannot use is left out, and one warning lists it") {
    TiledProject project;
    const TiledPlan plan = project.import(mapOf(
        R"({"id": 1, "name": "Sky", "type": "imagelayer", "image": "sky.png"},)" +
        layer(2, "Tiles", empty, R"(, "parallaxx": 0.5, "tintcolor": "#ff0000", "mode": "add")") + "," +
        objects(3, "Things", object(1, "Sign", R"("x": 0, "y": 0, "width": 9, "height": 9, "text": {"text": "Hello"})") + "," +
            object(2, "A", R"("x": 0, "y": 0, "properties": [{"name": "stats", "type": "class", "value": {}}])"))));
    for (const char* part : {"image layers", "parallax", "tint colours", "blend modes", "text objects", "\"stats\""}) {
        CAPTURE(part);
        CHECK(plan.warning.find(part) != std::string::npos);
    }
    project.place();
    CHECK_FALSE(project.document.scene().find("Sign"));
    CHECK_FALSE(project.document.scene().find("Sky"));
}

TEST_CASE("a map that cannot be imported says why, and nothing is written") {
    TiledProject project;
    std::string tileset = ground;
    const auto with = [&](std::string_view old, std::string_view text) {
        const auto at = tileset.find(old);
        REQUIRE(at != std::string::npos);
        tileset.replace(at, old.size(), text);
        project.write("ground.tsj", tileset);
        return mapOf(layer(1, "Tiles", empty));
    };
    std::string map;
    std::string message;
    SECTION("isometric") {
        map = R"({"type": "map", "orientation": "isometric"})";
        message = "isometric";
    }
    SECTION("hexagonal") {
        map = R"({"type": "map", "orientation": "hexagonal"})";
        message = "hexagonal";
    }
    SECTION("compressed") {
        map = mapOf(layer(1, "Tiles", R"("eJw=")", R"(, "encoding": "base64", "compression": "zlib")"));
        message = "compressed";
    }
    SECTION("separate images") {
        map = with(R"("image": "images\/ground.png")", R"("class": "")");
        message = "separate images";
    }
    SECTION("a tileset in XML") {
        map = mapOf(layer(1, "Tiles", empty), "", R"({"firstgid": 1, "source": "ground.tsx"})");
        message = "Export As";
    }
    SECTION("a concave shape") {
        map = with(R"({"x": 16, "y": 0}, {"x": 16, "y": -16})", R"({"x": 16, "y": 0}, {"x": 4, "y": -4}, {"x": 0, "y": -16})");
        message = "convex";
    }
    SECTION("a round shape") {
        map = with(R"("width": 16, "height": 16, "rotation": 0)", R"("width": 16, "height": 16, "ellipse": true)");
        message = "not a rectangle";
    }
    SECTION("a template") {
        map = mapOf(objects(1, "Things", R"({"id": 1, "template": "chest.tj", "x": 0, "y": 0})"));
        message = "template";
    }
    SECTION("another size of tiles") {
        map = with(R"("tileheight": 16)", R"("tileheight": 32)");
        map = mapOf(layer(1, "Tiles", "[1, 0, 0, 0, 0, 0]"));
        message = "16 by 32";
    }
    SECTION("a tile that no tileset has") {
        map = mapOf(layer(1, "Tiles", "[99, 0, 0, 0, 0, 0]"));
        message = "no tileset has the tile 99";
    }
    SECTION("too few tiles") {
        map = mapOf(layer(1, "Tiles", "[1]"));
        message = "1 tiles instead of 6";
    }
    SECTION("no map at all") {
        map = R"({"type": "tileset"})";
        message = "is not a map";
    }
    const auto plan = project.plan(map);
    REQUIRE_FALSE(plan.ok());
    INFO(plan.error().text());
    CHECK(plan.error().text().find(message) != std::string::npos);
    CHECK_FALSE(project.has("level.prefab"));
    CHECK_FALSE(project.has("ground.tileset"));

    project.write("old.tmx", "<map/>");
    CHECK(planTiledImport(project.document, project.path("old.tmx"), "res://old.prefab").error().text().find("Export As")
          != std::string::npos);
}
