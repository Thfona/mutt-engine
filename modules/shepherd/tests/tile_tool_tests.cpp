#include "mutt/shepherd/tile_tools.h"

#include <catch2/generators/catch_generators.hpp>

#include "headless_editor.h"
#include "mutt/dalmatian/image.h"

using namespace mutt;
using namespace mutt::shepherd;
using namespace mutt::shepherd::test;
using dachshund::Cell;
using dachshund::CellArea;
using dachshund::Tilemap;

namespace {

constexpr CellArea visible{{-10, -10}, {10, 10}};

// Eight tiles of 16 pixels in two rows.
terrier::HeadlessOptions project() {
    const dalmatian::Image image{{64, 32}, std::vector<std::byte>(std::size_t{64} * 32 * 4, std::byte{255})};
    const auto png = dalmatian::encodePng(image);
    REQUIRE(png.ok());
    return {.files = {{"tiles.png", std::string(reinterpret_cast<const char*>(png->data()), png->size())},
                      {"some.tileset", R"({"format": "mutt.tileset", "version": 1, "texture": {"path": "res://tiles.png"},
                          "tileSize": [16, 16], "tiles": {"1": {"collision": "full"}}})"}}};
}

struct Painting : HeadlessEditor {
    Painting() : HeadlessEditor(project()) {
        document.create();
        const auto added = addTilemap(document, "res://some.tileset", {3, 4});
        REQUIRE(added.ok());
        layer = *added;
    }
    TileLayer layer;

    Tilemap& map() const {
        Tilemap* tilemap = findTilemap(document, layer.object, layer.component);
        REQUIRE(tilemap);
        return *tilemap;
    }
    TileStroke begin(TileTool tool, Cell start, TileBlock block = {}) {
        return {document, layer, tool, std::move(block), start, visible};
    }
    void stroke(TileTool tool, const std::vector<Cell>& path, TileBlock block = {}) {
        TileStroke stroke = begin(tool, path.front(), std::move(block));
        for (const Cell cell : path) {
            stroke.moveTo(cell);
        }
        REQUIRE(stroke.commit().ok());
    }
    // The tiles of an area as text, from the top down. An empty cell is a dot.
    std::string picture(const CellArea& area) const {
        std::string text;
        for (int y = area.high.y; y >= area.low.y; --y) {
            for (int x = area.low.x; x <= area.high.x; ++x) {
                const int tile = map().getTile(x, y);
                text += tile < 0 ? '.' : static_cast<char>('0' + tile);
            }
            text += y > area.low.y ? "/" : "";
        }
        return text;
    }
};

TileBlock single(int tile) { return {1, 1, {tile}}; }
// The two left columns of the image: 0 1 above 4 5.
const TileBlock square{2, 2, {4, 5, 0, 1}};

}  // namespace

TEST_CASE("a fast stroke has no gaps and is one undo step") {
    Painting p;
    const std::string before = p.text();
    p.stroke(TileTool::Brush, {{0, 0}, {5, 0}, {5, 3}}, single(2));
    CHECK(p.picture({{0, 0}, {5, 3}}) == ".....2/.....2/.....2/222222");
    CHECK(p.document.history().nextUndo()->name == "Paint Tiles");
    // Only the painted cells are kept.
    CHECK(p.document.history().nextUndo()->objects.empty());
    REQUIRE(p.document.history().nextUndo()->tiles.size() == 1);
    CHECK(p.document.history().nextUndo()->tiles[0].after.size() == 9);

    const std::string after = p.text();
    REQUIRE(p.document.undo().ok());
    CHECK(p.text() == before);
    REQUIRE(p.document.redo().ok());
    CHECK(p.text() == after);
}

TEST_CASE("a block that is dragged along repeats its pattern") {
    Painting p;
    p.stroke(TileTool::Brush, {{0, 1}, {3, 1}}, square);
    CHECK(p.picture({{0, 0}, {4, 1}}) == "01010/45454");
}

TEST_CASE("the empty cells of a block leave the map as it is") {
    Painting p;
    p.stroke(TileTool::Brush, {{1, 0}}, single(7));
    p.stroke(TileTool::Brush, {{0, 0}}, {2, 1, {3, -1}});
    CHECK(p.picture({{0, 0}, {1, 0}}) == "37");
}

TEST_CASE("the eraser clears cells, and nothing is kept if they were empty") {
    Painting p;
    p.stroke(TileTool::Rectangle, {{0, 0}, {2, 2}}, single(1));
    p.stroke(TileTool::Eraser, {{0, 0}, {2, 2}});
    CHECK(p.picture({{0, 0}, {2, 2}}) == "11./1.1/.11");
    const std::size_t commands = p.document.history().commandCount();
    p.stroke(TileTool::Eraser, {{8, 8}, {9, 9}});
    CHECK(p.document.history().commandCount() == commands);
}

TEST_CASE("a rectangle follows the pointer and gives back what it covered") {
    Painting p;
    p.stroke(TileTool::Brush, {{3, 3}}, single(6));
    TileStroke stroke = p.begin(TileTool::Rectangle, {1, 1}, square);
    stroke.moveTo({4, 4});
    CHECK(p.picture({{0, 0}, {5, 5}}) == "....../.0101./.4545./.0101./.4545./......");
    CHECK(stroke.area() == CellArea{{1, 1}, {4, 4}});
    stroke.moveTo({0, 0});
    CHECK(p.picture({{0, 0}, {5, 5}}) == "....../....../...6../....../01..../45....");
    REQUIRE(stroke.commit().ok());
    REQUIRE(p.document.undo().ok());
    CHECK(p.picture({{0, 0}, {3, 3}}) == "...6/..../..../....");
}

TEST_CASE("a stroke that is given up leaves no trace") {
    Painting p;
    const std::string before = p.text();
    const std::size_t commands = p.document.history().commandCount();
    {
        TileStroke stroke = p.begin(TileTool::Brush, {0, 0}, square);
        stroke.moveTo({20, -40});
        CHECK(p.text() != before);
        stroke.cancel();
        CHECK(p.text() == before);
    }
    CHECK(p.document.history().commandCount() == commands);
}

TEST_CASE("a fill replaces connected cells with the same tile") {
    Painting p;
    p.stroke(TileTool::Rectangle, {{0, 0}, {4, 4}}, single(1));
    p.stroke(TileTool::Rectangle, {{1, 1}, {3, 3}}, single(2));
    p.stroke(TileTool::Fill, {{2, 2}}, single(3));
    CHECK(p.picture({{0, 0}, {4, 4}}) == "11111/13331/13331/13331/11111");
    REQUIRE(p.document.undo().ok());
    CHECK(p.picture({{0, 0}, {4, 4}}) == "11111/12221/12221/12221/11111");
}

TEST_CASE("filling an empty area ends at what is used and visible") {
    Painting p;
    p.stroke(TileTool::Brush, {{20, 0}}, single(1));
    p.stroke(TileTool::Fill, {{0, 0}}, single(2));
    CHECK(p.map().usedArea() == CellArea{{-10, -10}, {20, 10}});
    CHECK(p.map().getTile(20, 0) == 1);
}

TEST_CASE("an area that is too large is refused and changes nothing") {
    Painting p;
    const std::string before = p.text();
    TileStroke stroke = p.begin(TileTool::Rectangle, {0, 0}, single(1));
    stroke.moveTo({100'000, 100'000});
    CHECK_FALSE(stroke.commit().ok());
    CHECK(p.text() == before);

    const CellArea huge{{-1'000'000, -1'000'000}, {1'000'000, 1'000'000}};
    TileStroke fill(p.document, p.layer, TileTool::Fill, single(1), {0, 0}, huge);
    CHECK_FALSE(fill.commit().ok());
    CHECK(p.text() == before);
}

TEST_CASE("a tile that the tileset does not have is refused") {
    Painting p;
    TileStroke stroke = p.begin(TileTool::Brush, {0, 0}, single(8));
    CHECK(stroke.commit().error().text().find("there is no tile 8") != std::string::npos);
    CHECK_FALSE(p.map().usedArea());
}

TEST_CASE("blocks are taken from the palette and from the map") {
    CHECK(blockOfPalette(5, 5, 4) == single(5));
    CHECK(blockOfPalette(0, 5, 4) == square);
    CHECK(blockOfPalette(4, 1, 4) == square);  // from the other corners

    Painting p;
    p.stroke(TileTool::Brush, {{0, 1}}, square);
    TileStroke pick = p.begin(TileTool::Pick, {2, 0});
    pick.moveTo({0, 1});
    CHECK(blockOfMap(p.map(), pick.area()) == TileBlock{3, 2, {4, 5, -1, 0, 1, -1}});
    CHECK(pick.commit().ok());
}

TEST_CASE("a new layer fits to the others and is drawn above them") {
    Painting p;
    {
        CommandScope edit(p.document, "Prepare");
        edit.object(p.layer.object).set("transform.position", Vec2{1, 2}).set("Tilemap.order", std::int64_t{4});
        REQUIRE(edit.commit().ok());
    }
    const auto second = addTileLayer(p.document, p.layer);
    REQUIRE(second.ok());
    CHECK(second->name == "Layer 2");
    const auto third = addTileLayer(p.document, p.layer);
    REQUIRE(third.ok());
    CHECK(third->name == "Layer 3");

    const Tilemap& map = *findTilemap(p.document, third->object, third->component);
    CHECK(map.gameObject().parent() == p.document.scene().find("Tilemap"));
    CHECK(map.tileset().path() == "res://some.tileset");
    CHECK(map.cellSize() == p.map().usedCellSize());
    CHECK(map.order() == 6);
    CHECK(map.transform().position() == Vec2{1, 2});
    CHECK(tileLayers(p.document) == std::vector<TileLayer>{p.layer, *second, *third});
    REQUIRE(p.document.undo().ok());
    CHECK(tileLayers(p.document).size() == 2);
}

TEST_CASE("a map without a parent gets its next layer as a child") {
    Painting p;
    {
        CommandScope edit(p.document, "Prepare");
        edit.object(p.layer.object).setParent({});
        REQUIRE(edit.commit().ok());
    }
    const auto second = addTileLayer(p.document, p.layer);
    REQUIRE(second.ok());
    const corgi::GameObject* object = p.document.find(second->object);
    CHECK(object->parent() == p.document.find(p.layer.object));
    CHECK(object->transform().position() == Vec2{0, 0});
}

TEST_CASE("a block is mirrored and turned as one picture") {
    using dachshund::PlacedTile;
    // 1 2 3 are above 4 5 6.
    const TileBlock block{3, 2, {4, 5, 6, 1, 2, 3}};
    TileBlock changed = block;
    changed.mirrorX();
    CHECK(changed == TileBlock{3, 2, {{6, {true, 0}}, {5, {true, 0}}, {4, {true, 0}}, {3, {true, 0}}, {2, {true, 0}}, {1, {true, 0}}}});
    changed.mirrorX();
    CHECK(changed == block);
    changed.turn();
    // 3 6 are above 2 5 and 1 4.
    CHECK(changed == TileBlock{2, 3, {{1, {false, 90}}, {4, {false, 90}}, {2, {false, 90}}, {5, {false, 90}}, {3, {false, 90}}, {6, {false, 90}}}});
    for (int i = 0; i < 3; ++i) {
        changed.turn();
    }
    CHECK(changed == block);

    // Mirroring in both directions is half a turn.
    changed.mirrorX();
    changed.mirrorY();
    TileBlock other = block;
    other.turn();
    other.turn();
    CHECK(changed == other);
}

TEST_CASE("a stroke keeps the orientation of its tiles, also when it is undone and picked") {
    Painting p;
    const dachshund::TileOrientation across{true, 90};
    p.stroke(TileTool::Brush, {{0, 0}, {2, 0}}, {1, 1, {{3, across}}});
    CHECK(p.map().placedTile({1, 0}) == dachshund::PlacedTile(3, across));
    CHECK(blockOfMap(p.map(), {{0, 0}, {0, 0}}) == TileBlock{1, 1, {{3, across}}});
    p.stroke(TileTool::Brush, {{1, 0}}, {1, 1, {3}});
    CHECK(p.map().placedTile({1, 0}) == dachshund::PlacedTile(3));
    REQUIRE(p.document.undo().ok());
    CHECK(p.map().placedTile({1, 0}) == dachshund::PlacedTile(3, across));
    // Filling goes by the number.
    p.stroke(TileTool::Brush, {{1, 0}}, {1, 1, {3}});
    p.stroke(TileTool::Fill, {{0, 0}}, {1, 1, {4}});
    CHECK(p.picture({{0, 0}, {3, 0}}) == "444.");
}
