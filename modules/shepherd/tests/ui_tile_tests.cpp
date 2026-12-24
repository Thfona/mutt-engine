#include <catch2/catch_test_macros.hpp>

#include "headless_editor.h"
#include "mutt/engine/engine.h"
#include "mutt/shepherd/asset_commands.h"
#include "mutt/shepherd/asset_data.h"
#include "mutt/shepherd/object_commands.h"
#include "ui_driver.h"

using namespace mutt;
using namespace mutt::shepherd;
using namespace mutt::shepherd::test;
using dachshund::Tile;
using dachshund::Tilemap;

namespace {

constexpr ImGuiKeyChord ctrl = ImGuiMod_Ctrl;
constexpr const char* tileset = "res://ground.tileset";
constexpr const char* clip = "res://walk.anim";

// Four by two tiles of 16 pixels.
struct TilesUi : UiDriver {
    TilesUi() {
        const std::string project = makeProject();
        const dalmatian::Image image{{64, 32}, std::vector<std::byte>(std::size_t{64} * 32 * 4, std::byte{255})};
        const auto png = dalmatian::encodePng(image);
        REQUIRE(platform().files().writeAtomic(project + "/tiles.png",
                                               std::string_view(reinterpret_cast<const char*>(png->data()),
                                                                png->size())).ok());
        start(project);
        REQUIRE(createTileset(document(), "res://", "ground", "res://tiles.png", {16, 16}).ok());
        REQUIRE(createClip(document(), "res://", "walk", "res://tiles.png", {16, 16}).ok());
        frames(2);
    }
    void createTilemap() {
        clickTab("Tiles");
        click("##tileset", "Tiles");
        click(tileset);
        click("Create tilemap");
        frames(2);
    }
    // The middle of a tile, or of a part of an image, in a control that shows all of them.
    ImVec2 part(const char* control, const char* window, int column, int row) {
        const ImRect area = areaOf(control, window);
        return {area.Min.x + area.GetWidth() * (static_cast<float>(column) + 0.5f) / 4.0f,
                area.Min.y + area.GetHeight() * (static_cast<float>(row) + 0.5f) / 2.0f};
    }
    ImVec2 tile(int column, int row, const char* page = "Tiles/Tiles") { return part("Palette", page, column, row); }
    Tilemap& map() {
        const TileLayer& layer = session().painting.layer;
        Tilemap* tilemap = findTilemap(document(), layer.object, layer.component);
        REQUIRE(tilemap);
        return *tilemap;
    }
    ImVec2 cell(int x, int y) {
        const Vec2 size = map().usedCellSize();
        return editor().scenePanel().toWindow(map().transform().toWorld(
            {(static_cast<float>(x) + 0.5f) * size.x, (static_cast<float>(y) + 0.5f) * size.y}));
    }
    int problems() { return static_cast<int>(editor().notices().list().size()); }
    ClipData animation() { return readClip(document(), clip).value(); }
};

}  // namespace

TEST_CASE("a map is painted with tiles of the palette, and each stroke is undone at once") {
    TilesUi ui;
    ui.createTilemap();
    CHECK(ui.session().painting.on);
    ui.drag(ui.tile(0, 0), ui.tile(1, 1));
    CHECK(ui.session().painting.block == TileBlock{2, 2, {4, 5, 0, 1}});
    ui.drag(ui.cell(0, 0), ui.cell(5, 0));
    CHECK(ui.map().getTile(0, 0) == 0);
    CHECK(ui.map().getTile(5, 0) == 1);
    CHECK(ui.map().getTile(5, -1) == 5);
    CHECK(ui.map().usedArea() == dachshund::CellArea{{0, -1}, {6, 0}});

    ui.clickAt(ui.tile(3, 0));
    ui.key(ImGuiKey_U);
    ui.drag(ui.cell(-3, 1), ui.cell(-1, 3));
    CHECK(ui.map().getTile(-2, 2) == 3);
    ui.key(ImGuiKey_G);
    ui.clickAt(ui.tile(2, 1));
    ui.clickAt(ui.cell(-2, 2));
    CHECK(ui.map().getTile(-3, 3) == 6);
    ui.key(ImGuiKey_D);
    ui.clickAt(ui.cell(-2, 2));
    CHECK(ui.map().getTile(-2, 2) == Tilemap::empty);

    ui.key(ctrl | ImGuiKey_Z);
    CHECK(ui.map().getTile(-2, 2) == 6);
    ui.key(ctrl | ImGuiKey_Z);
    CHECK(ui.map().getTile(-2, 2) == 3);
    ui.key(ctrl | ImGuiKey_Z);
    ui.key(ctrl | ImGuiKey_Z);
    CHECK_FALSE(ui.map().usedArea());
    CHECK(ui.problems() == 0);
    CHECK(ui.log().errorCount() == 0);
}

TEST_CASE("tiles are picked from the map and painted again") {
    TilesUi ui;
    ui.createTilemap();
    ui.drag(ui.tile(2, 0), ui.tile(3, 0));
    ui.clickAt(ui.cell(0, 0));
    ui.clickAt(ui.tile(0, 0));
    ui.key(ImGuiKey_I);
    ui.drag(ui.cell(0, 0), ui.cell(1, 0));
    CHECK(ui.session().painting.tool == TileTool::Brush);
    CHECK(ui.session().painting.block == TileBlock{2, 1, {2, 3}});
    // An empty area is no use.
    ui.key(ImGuiKey_I);
    ui.clickAt(ui.cell(3, 3));
    CHECK(ui.session().painting.tool == TileTool::Pick);
}

TEST_CASE("the chosen tiles are mirrored and turned with keys") {
    TilesUi ui;
    ui.createTilemap();
    ui.drag(ui.tile(2, 0), ui.tile(3, 0));
    ui.key(ImGuiKey_X);
    CHECK(ui.session().painting.block == TileBlock{2, 1, {{3, {true, 0}}, {2, {true, 0}}}});
    ui.key(ImGuiKey_Z);
    CHECK(ui.session().painting.block.height == 2);
    ui.clickAt(ui.cell(0, 1));
    CHECK(ui.map().placedTile({0, 1}) == dachshund::PlacedTile(2, {true, 90}));
    CHECK(ui.map().placedTile({0, 0}) == dachshund::PlacedTile(3, {true, 90}));
    ui.click("Mirror Y", "Tiles");
    CHECK(ui.session().painting.block.at(0, 0) == dachshund::PlacedTile(2, {false, 90}));
    CHECK(ui.problems() == 0);
}

TEST_CASE("the palette shows the parts of a combined tileset, and paints with their numbers") {
    TilesUi ui;
    ui.createTilemap();
    REQUIRE(createTileset(ui.document(), "res://", "other", "res://tiles.png", {16, 16}).ok());
    REQUIRE(ui.platform().files().writeAtomic(ui.session().engine().project().folder + "/all.tileset",
        R"({"format": "mutt.tileset", "version": 2, "tilesets": [{"first": 0, "tileset": {"path": "res://ground.tileset"}},
            {"first": 100, "tileset": {"path": "res://other.tileset"}}]})").ok());
    REQUIRE(ui.session().engine().assets().openIndex(labrador::IndexSource::Scan).ok());
    ui.map().setTileset(ui.session().engine().assets().load<dachshund::Tileset>("res://all.tileset"));
    ui.frames(2);
    ui.click("##part", "Tiles");
    ui.click("res://other.tileset");
    ui.frames(2);
    ui.clickAt(ui.tile(2, 1));
    CHECK(ui.session().painting.block == TileBlock{1, 1, {106}});
    ui.clickAt(ui.cell(0, 0));
    CHECK(ui.map().getTile(0, 0) == 106);
    CHECK(ui.log().errorCount() == 0);
}

TEST_CASE("Escape gives up a stroke, and then ends painting") {
    TilesUi ui;
    ui.createTilemap();
    ui.moveTo(ui.cell(0, 0));
    ui.button(0, true);
    ui.moveTo(ui.cell(3, 0));
    REQUIRE(ui.map().usedArea());
    CHECK_FALSE(ui.session().canEdit());
    ui.key(ImGuiKey_Escape);
    CHECK_FALSE(ui.map().usedArea());
    CHECK(ui.session().painting.on);
    ui.button(0, false);
    CHECK_FALSE(ui.map().usedArea());
    ui.key(ImGuiKey_Escape);
    CHECK_FALSE(ui.session().painting.on);
    // Now the mouse selects again.
    ui.clickAt(ui.cell(0, 0));
    CHECK_FALSE(ui.map().usedArea());
}

TEST_CASE("painting ends with a transform tool and with leaving the panel") {
    TilesUi ui;
    ui.createTilemap();
    ui.key(ImGuiKey_W);
    CHECK_FALSE(ui.session().painting.on);
    ui.key(ImGuiKey_B);
    CHECK(ui.session().painting.on);
    ui.clickTab("Inspector");
    ui.frames(2);
    CHECK_FALSE(ui.session().painting.on);
    ui.key(ImGuiKey_B);
    CHECK_FALSE(ui.session().painting.on);
}

TEST_CASE("other layers are dimmed while one is painted, and that is not saved") {
    TilesUi ui;
    ui.createTilemap();
    Tilemap& first = ui.map();
    const std::string before = ui.document().text().value();
    ui.click("+##layer", "Tiles");
    ui.frames(2);
    Tilemap& second = ui.map();
    REQUIRE(&second != &first);
    CHECK(first.dimming() < 0.5f);
    CHECK(second.dimming() == 1.0f);
    ui.click("Hide", "Tiles");
    CHECK(first.dimming() == 0.0f);
    ui.clickAt(ui.cell(0, 0));
    CHECK(second.getTile(0, 0) == 0);
    CHECK(first.getTile(0, 0) == Tilemap::empty);
    ui.key(ImGuiKey_Escape);
    ui.frames(1);
    CHECK(first.dimming() == 1.0f);
    ui.key(ctrl | ImGuiKey_Z);
    ui.key(ctrl | ImGuiKey_Z);
    CHECK(ui.document().text().value() == before);
}

TEST_CASE("clicking tiles of a tileset makes them solid, and a shape is drawn for one") {
    TilesUi ui;
    ui.doubleClick("ground.tileset", "Files");
    ui.frames(3);
    const auto collision = [&](int number) {
        const TilesetData data = readTileset(ui.document(), tileset).value();
        const auto tile = data.tiles.find(number);
        return tile == data.tiles.end() ? Tile{} : tile->second;
    };
    const char* page = "Tiles/Collision";
    ui.drag(ui.tile(0, 0, page), ui.tile(2, 0, page));
    ui.frames(2);
    CHECK(collision(0).collision == Tile::Collision::Full);
    CHECK(collision(2).collision == Tile::Collision::Full);
    CHECK(collision(3).collision == Tile::Collision::None);
    ui.clickAt(ui.tile(1, 0, page));
    ui.frames(2);
    CHECK(collision(1).collision == Tile::Collision::None);

    ui.clickAt(ui.tile(3, 1, page));
    ui.frames(2);
    CHECK(collision(7).collision == Tile::Collision::Full);
    ui.reveal("Shape of the tile", "Tiles");
    ui.click("Shape", "Tiles");
    const ImRect shape = ui.areaOf("Shape of the tile", "Tiles");
    ui.clickAt({shape.Min.x + 1, shape.Max.y - 1});
    ui.clickAt({shape.Max.x - 1, shape.Max.y - 1});
    CHECK(collision(7).collision == Tile::Collision::Full);  // not a shape yet
    ui.clickAt({shape.Max.x - 1, shape.Min.y + 1});
    ui.frames(2);
    CHECK(collision(7).polygon == std::vector<Vec2>{{0, 0}, {16, 0}, {16, 16}});
    ui.drag({shape.Max.x - 1, shape.Min.y + 1}, {shape.Max.x - 1, shape.GetCenter().y});
    ui.frames(2);
    CHECK(collision(7).polygon == std::vector<Vec2>{{0, 0}, {16, 0}, {16, 8}});
    // A click in the image does not destroy it.
    ui.clickAt(ui.tile(3, 1, page));
    ui.frames(2);
    CHECK(collision(7).collision == Tile::Collision::Polygon);

    ui.key(ctrl | ImGuiKey_Z);
    ui.key(ctrl | ImGuiKey_Z);
    CHECK(collision(7).collision == Tile::Collision::Full);
    CHECK(ui.problems() == 0);
    CHECK_FALSE(ui.document().isChanged());
}

TEST_CASE("a tile becomes one-way and gets properties, which its collision does not affect") {
    TilesUi ui;
    ui.doubleClick("ground.tileset", "Files");
    ui.frames(3);
    const auto tile = [&](int number) {
        const TilesetData data = readTileset(ui.document(), tileset).value();
        const auto found = data.tiles.find(number);
        return found == data.tiles.end() ? Tile{} : found->second;
    };
    ui.clickAt(ui.tile(1, 0, "Tiles/Collision"));
    ui.frames(2);
    ui.reveal("One-way", "Tiles");
    ui.click("One-way", "Tiles");
    ui.frames(2);
    CHECK(tile(1).oneWay);
    CHECK(tile(1).collision == Tile::Collision::None);

    ui.reveal("Add property", "Tiles");
    ui.fill("##property", "damage", "Tiles");
    ui.click("Add property", "Tiles");
    ui.frames(2);
    ui.reveal("damage", "Tiles");
    ui.fill("damage", "2.5", "Tiles");
    ui.key(ImGuiKey_Enter);
    ui.frames(2);
    CHECK(tile(1).properties.at("damage") == collie::Value(2.5));
    ui.reveal("Add property", "Tiles");
    ui.fill("##property", "surface", "Tiles");
    ui.click("##kind", "Tiles");
    ui.click("Text");
    ui.click("Add property", "Tiles");
    ui.frames(2);
    ui.reveal("surface", "Tiles");
    ui.fill("surface", "ice", "Tiles");
    ui.key(ImGuiKey_Enter);
    ui.frames(2);
    CHECK(tile(1).properties.at("surface") == collie::Value("ice"));

    ui.reveal("Solid", "Tiles");
    ui.click("Solid", "Tiles");
    ui.frames(2);
    CHECK_FALSE(tile(1).oneWay);
    CHECK(tile(1).collision == Tile::Collision::Full);
    CHECK(tile(1).properties.size() == 2);
    ui.reveal("Remove", "Tiles");
    ui.click("Remove", "Tiles");
    ui.frames(2);
    CHECK(tile(1).properties.size() == 1);
    ui.key(ctrl | ImGuiKey_Z);
    CHECK(tile(1).properties.size() == 2);
    CHECK(ui.problems() == 0);
}

TEST_CASE("the size of tiles is changed, and a size that makes no sense is refused") {
    TilesUi ui;
    ui.doubleClick("ground.tileset", "Files");
    ui.frames(3);
    ui.fill("Margin", "-2", "Tiles");
    ui.key(ImGuiKey_Enter);
    ui.frames(2);
    CHECK(ui.problems() == 1);
    CHECK(readTileset(ui.document(), tileset)->margin == 0);
    ui.fill("Spacing", "2", "Tiles");
    ui.key(ImGuiKey_Enter);
    ui.frames(2);
    CHECK(readTileset(ui.document(), tileset)->spacing == 2);
    CHECK(ui.problems() == 1);
}

TEST_CASE("frames are added to a clip, moved, timed, and deleted") {
    TilesUi ui;
    ui.doubleClick("walk.anim", "Files");
    ui.frames(3);
    REQUIRE(ui.animation().frames.size() == 8);
    const char* line = "Animation/Timeline";

    ui.click("Frame 3", line);
    ui.key(ImGuiKey_Delete);
    ui.frames(2);
    REQUIRE(ui.animation().frames.size() == 7);
    CHECK(ui.animation().frames[2].region.x == 48);

    ui.clickAt(ui.part("Image", "Animation/Parts", 1, 1));
    ui.frames(2);
    REQUIRE(ui.animation().frames.size() == 8);
    CHECK(ui.animation().frames.back().region == Rect{16, 16, 16, 16});

    // Without a selection, the duration is for all frames.
    ui.fill("##duration", "0.25", "Animation");
    ui.key(ImGuiKey_Enter);
    ui.frames(2);
    CHECK(ui.animation().frames.front().duration == 0.25);
    CHECK(ui.animation().frames.back().duration == 0.25);
    ui.fill("##duration", "0", "Animation");
    ui.key(ImGuiKey_Enter);
    ui.frames(2);
    CHECK(ui.problems() == 1);
    CHECK(ui.animation().frames.front().duration == 0.25);

    ui.click("Loops", "Animation");
    ui.frames(2);
    CHECK_FALSE(ui.animation().loop);
    ui.key(ctrl | ImGuiKey_Z);
    CHECK(ui.animation().loop);
}

TEST_CASE("frames are dragged onto the timeline and along it") {
    TilesUi ui;
    {
        ClipData data = ui.animation();
        data.frames.resize(3);
        REQUIRE(changeClip(ui.document(), clip, "Prepare", data).ok());
    }
    ui.doubleClick("walk.anim", "Files");
    ui.frames(3);
    const char* line = "Animation/Timeline";
    const auto places = [&] {
        std::string text;
        for (const auto& frame : ui.animation().frames) {
            text += std::to_string(static_cast<int>(frame.region.x) / 16 + static_cast<int>(frame.region.y) / 4);
        }
        return text;
    };
    const ImRect first = ui.areaOf("Frame 1", line);
    const ImVec2 left{first.Min.x + 3, first.GetCenter().y};
    ui.drag(ui.part("Image", "Animation/Parts", 3, 1), left);
    ui.frames(2);
    CHECK(places() == "7012");
    ui.drag(ui.centerOf("Frame 3", line), left);
    ui.frames(2);
    CHECK(places() == "1702");
    ui.key(ctrl | ImGuiKey_Z);
    CHECK(places() == "7012");
    CHECK(ui.problems() == 0);
}

TEST_CASE("the preview plays the clip at its speed") {
    TilesUi ui;
    ui.doubleClick("walk.anim", "Files");
    ui.frames(3);
    CHECK(ui.has("Pause###play", "Animation/Preview"));
    ui.click("Loop", "Animation/Preview");
    // Eight frames of a tenth of a second.
    ui.frames(60);
    CHECK(ui.has("Play###play", "Animation/Preview"));
    ui.click("Play###play", "Animation/Preview");
    CHECK(ui.has("Pause###play", "Animation/Preview"));
}
