#include "mutt/shepherd/asset_data.h"

#include <cmath>
#include <map>

#include "headless_editor.h"
#include "mutt/dalmatian/image.h"
#include "mutt/shepherd/asset_commands.h"
#include "mutt/shepherd/tile_tools.h"

using namespace mutt;
using namespace mutt::shepherd;
using namespace mutt::shepherd::test;
using dachshund::Tile;

namespace {

constexpr const char* tileset = "res://some.tileset";
constexpr const char* clip = "res://walk.anim";

struct Files : HeadlessEditor {
    Files()
        : HeadlessEditor({.files = [] {
              const dalmatian::Image image{{64, 32},
                                           std::vector<std::byte>(std::size_t{64} * 32 * 4, std::byte{255})};
              const auto png = dalmatian::encodePng(image);
              return std::map<std::string, std::string>{
                  {"tiles.png", std::string(reinterpret_cast<const char*>(png->data()), png->size())}};
          }()}) {
        document.create();
        REQUIRE(createTileset(document, "res://", "some", "res://tiles.png", {16, 16}).ok());
        REQUIRE(createClip(document, "res://", "walk", "res://tiles.png", {16, 16}).ok());
    }
    std::string read(const char* path) {
        return engine.platform().files().readText(newfoundland::joinPath(engine.projectFolder(), path + 6)).value();
    }
};

}  // namespace

TEST_CASE("solid tiles take effect in the open scene at once, and can be undone") {
    Files f;
    const auto layer = addTilemap(f.document, tileset, {});
    REQUIRE(layer.ok());
    dachshund::Tilemap& map = *findTilemap(f.document, layer->object, layer->component);
    TileStroke stroke(f.document, *layer, TileTool::Rectangle, {1, 1, {5}}, {0, 0}, {});
    stroke.moveTo({3, 1});
    REQUIRE(stroke.commit().ok());
    const auto shapes = [&] {
        map.updateTileset();
        return map.shapes().size();
    };
    CHECK(shapes() == 0);
    const std::string before = f.read(tileset);

    REQUIRE(setCollision(f.document, tileset, {5, 2}, {.collision = Tile::Collision::Full}).ok());
    CHECK(shapes() == 1);
    CHECK(readTileset(f.document, tileset)->tiles.size() == 2);
    REQUIRE(setCollision(f.document, tileset, {5}, {Tile::Collision::Polygon, {{0, 0}, {16, 0}, {16, 8.5f}}}).ok());
    CHECK(shapes() == 8);

    REQUIRE(f.document.undo().ok());
    CHECK(shapes() == 1);
    REQUIRE(f.document.undo().ok());
    CHECK(shapes() == 0);
    CHECK(f.read(tileset) == before);
}

TEST_CASE("a tileset that the engine would not load is not written") {
    Files f;
    const std::string before = f.read(tileset);
    const std::size_t commands = f.document.history().commandCount();
    CHECK_FALSE(setCollision(f.document, tileset, {1}, {Tile::Collision::Polygon, {{0, 0}, {40, 0}, {0, 8}}}).ok());
    TilesetData data = *readTileset(f.document, tileset);
    data.tileSize = {0, 16};
    CHECK_FALSE(changeTileset(f.document, tileset, "Change", data).ok());
    CHECK(f.read(tileset) == before);
    CHECK(f.document.history().commandCount() == commands);
}

TEST_CASE("a change without a difference is no undo step") {
    Files f;
    const std::size_t commands = f.document.history().commandCount();
    REQUIRE(changeTileset(f.document, tileset, "Change", *readTileset(f.document, tileset)).ok());
    REQUIRE(changeClip(f.document, clip, "Change", *readClip(f.document, clip)).ok());
    REQUIRE(setCollision(f.document, tileset, {3}, {}).ok());
    CHECK(f.document.history().commandCount() == commands);
}

TEST_CASE("the points of a collision shape are put in order, and those inside are dropped") {
    const auto shape = collisionShape({{16, 16}, {0, 0}, {8, 4}, {16, 0}, {16, 8}, {0, 0}});
    REQUIRE(shape);
    CHECK(*shape == std::vector<Vec2>{{0, 0}, {16, 0}, {16, 16}});
    CHECK(collisionShape({{0, 0}, {4, 4}, {8, 8}})->size() < 3);
    CHECK(collisionShape({})->empty());
    std::vector<Vec2> circle;
    for (int i = 0; i < 9; ++i) {
        const float angle = toRadians(40.0f * static_cast<float>(i));
        circle.push_back({8 + 8 * std::cos(angle), 8 + 8 * std::sin(angle)});
    }
    CHECK_FALSE(collisionShape(circle));
}

TEST_CASE("frames of a clip are changed and moved") {
    Files f;
    ClipData data = *readClip(f.document, clip);
    REQUIRE(data.frames.size() == 8);
    CHECK(data.loop);
    CHECK(data.frames[5] == ClipData::Frame{{16, 16, 16, 16}, 0.1});
    const std::string before = f.read(clip);

    data.frames.resize(3);
    data.frames[1].duration = 0.25;
    data.loop = false;
    CHECK(moveFrames(data.frames, {0, 1}, 3) == 1);
    REQUIRE(changeClip(f.document, clip, "Change walk.anim", data).ok());

    const ClipData changed = *readClip(f.document, clip);
    REQUIRE(changed.frames.size() == 3);
    CHECK(changed.frames[0].region.x == 32);
    CHECK(changed.frames[2].duration == 0.25);
    CHECK_FALSE(changed.loop);
    REQUIRE(f.document.undo().ok());
    CHECK(f.read(clip) == before);

    data.frames.clear();
    CHECK_FALSE(changeClip(f.document, clip, "Change", data).ok());
}

TEST_CASE("frames keep their order when they are moved") {
    const auto moved = [](std::vector<std::size_t> which, std::size_t target) {
        std::vector<ClipData::Frame> frames;
        for (int i = 0; i < 5; ++i) {
            frames.push_back({{static_cast<float>(i), 0, 1, 1}, 0.1});
        }
        moveFrames(frames, which, target);
        std::string text;
        for (const auto& frame : frames) {
            text += static_cast<char>('0' + static_cast<int>(frame.region.x));
        }
        return text;
    };
    CHECK(moved({3}, 0) == "30124");
    CHECK(moved({0}, 5) == "12340");
    CHECK(moved({1, 3}, 3) == "02134");
    CHECK(moved({1}, 1) == "01234");
    CHECK(moved({1}, 2) == "01234");
}

TEST_CASE("the preview shows the frame that the game would show") {
    ClipData data;
    data.frames = {{{}, 0.1}, {{}, 0.3}, {{}, 0.1}};
    CHECK(frameAt(data, 0.0) == 0);
    CHECK(frameAt(data, 0.2) == 1);
    CHECK(frameAt(data, 0.45) == 2);
    CHECK(frameAt(data, 7.0) == 2);
    data.loop = true;
    CHECK(frameAt(data, 0.55) == 0);
    CHECK(frameAt(data, 5.2) == 1);
}

TEST_CASE("an image is cut from its top left, and a rest is left out") {
    const auto parts = cutImage({70, 40}, {32, 16});
    REQUIRE(parts.size() == 4);
    CHECK(parts[3] == Rect{32, 16, 32, 16});
    CHECK(cutImage({70, 40}, {0, 16}).empty());
}
