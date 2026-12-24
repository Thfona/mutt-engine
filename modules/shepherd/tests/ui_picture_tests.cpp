#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <fstream>

#include "mutt/shepherd/asset_commands.h"
#include "mutt/shepherd/asset_data.h"
#include "mutt/shepherd/object_commands.h"
#include "mutt/shepherd/tile_tools.h"
#include "ui_driver.h"

using namespace mutt;
using namespace mutt::shepherd;
using namespace mutt::shepherd::test;

namespace {

// Kept for people to look at.
void keep(const dalmatian::Image& image, const std::string& name) {
    std::filesystem::create_directories(MUTT_OUTPUT_FOLDER);
    const auto png = dalmatian::encodePng(image);
    REQUIRE(png.ok());
    std::ofstream(std::string(MUTT_OUTPUT_FOLDER) + "/" + name, std::ios::binary)
        .write(reinterpret_cast<const char*>(png->data()), static_cast<std::streamsize>(png->size()));
}

std::array<int, 3> pixel(const dalmatian::Image& image, ImVec2 position) {
    const std::size_t index = (static_cast<std::size_t>(position.y) * static_cast<std::size_t>(image.size.width) +
                               static_cast<std::size_t>(position.x)) * 4;
    return {static_cast<int>(image.pixels[index]), static_cast<int>(image.pixels[index + 1]),
            static_cast<int>(image.pixels[index + 2])};
}

}  // namespace

TEST_CASE("the window shows the scene inside its panel") {
    UiDriver ui(true);
    ui.start(ui.makeProject());
    const std::string_view components[] = {"SpriteRenderer", "BoxCollider"};
    const Id64 parent = *createObject(ui.document(), "Player", {}, {2, 1}, components);
    const std::string_view animated[] = {"Animator", "Rigidbody", "CircleCollider"};
    const Id64 child = *createObject(ui.document(), "Sword", parent, {-3, -2}, animated);
    {
        CommandScope edit(ui.document(), "Picture");
        for (const Id64 id : {parent, child}) {
            edit.object(id).set("SpriteRenderer.sprite",
                                collie::AssetPointer(ui.document().world().assets().loadUntyped(
                                    {{}, "res://square.png"}, "Texture", "a test")));
        }
        edit.object(child).set("transform.rotation", 30.0).set("SpriteRenderer.tint", Color{0.2f, 0.6f, 1.0f, 1.0f});
        edit.object(parent).set("transform.scale", Vec2{2, 2});
        REQUIRE(edit.commit().ok());
    }
    ui.session().selection.set({child, parent});
    ui.key(ImGuiKey_F);
    ui.session().selection.set({child});
    ui.frames(3);
    const dalmatian::Image picture = ui.picture();
    keep(picture, "editor.png");
    CHECK(pixel(picture, ui.editor().scenePanel().toWindow({2, 1.3f})) == std::array{255, 255, 255});
    const auto background = pixel(picture, ui.editor().scenePanel().toWindow({0.13f, 3.17f}));
    CHECK(background[0] < 80);

    ui.reveal("Add component", "Inspector");
    ui.click("Add component", "Inspector");
    ui.frames(2);
    keep(ui.picture(), "editor-components.png");
}

TEST_CASE("the start screen is drawn") {
    UiDriver ui(true);
    const std::string project = ui.makeProject("my game");
    ui.start(project);
    ui.stop();
    ui.start();
    ui.click("New project...");
    const dalmatian::Image picture = ui.picture();
    keep(picture, "editor-start.png");
    CHECK(std::ranges::adjacent_find(picture.pixels, std::ranges::not_equal_to()) != picture.pixels.end());
}

TEST_CASE("the Game view shows the running game through its own camera") {
    UiDriver ui(true);
    ui.start(ui.makeProject());
    const std::string_view components[] = {"SpriteRenderer"};
    const Id64 box = *createObject(ui.document(), "Box", {}, {}, components);
    {
        CommandScope edit(ui.document(), "Picture");
        edit.object(box)
            .set("SpriteRenderer.sprite", collie::AssetPointer(ui.document().world().assets().loadUntyped(
                                              {{}, "res://square.png"}, "Texture", "a test")))
            .set("SpriteRenderer.tint", Color{1, 0, 0, 1})
            .set("transform.scale", Vec2{2, 2});
        REQUIRE(edit.commit().ok());
    }
    ui.session().selection.set({box});
    ui.session().state.gameSize = "16:9";
    MUTT_LOG_WARN("script", "\"Box\" is only a square");
    ui.key(ImGuiKey_F5);
    ui.frames(5);

    const dalmatian::Image picture = ui.picture();
    keep(picture, "playing.png");

    const ImRect game = ui.editor().gamePanel().shownArea();
    CHECK(pixel(picture, game.GetCenter()) == std::array{255, 0, 0});
    CHECK(pixel(picture, {game.Min.x + 20, game.Min.y + 20}) != std::array{255, 0, 0});
    CHECK(game.GetWidth() / game.GetHeight() > 1.7f);
    CHECK(ui.log().errorCount() == 0);

    // The Scene view shows the game as well, through the camera of the editor.
    ui.key(ImGuiKey_F6);
    ui.clickTab("Scene");
    ui.frames(3);
    REQUIRE(ui.has("View", "Scene"));
    keep(ui.picture(), "playing-scene.png");
    CHECK(pixel(ui.picture(), ui.editor().scenePanel().toWindow({0.6f, 0.3f})) == std::array{255, 0, 0});
}

TEST_CASE("the Assets panel shows pictures of images, and the settings have their pages") {
    UiDriver ui(true);
    ui.start(ui.makeProject());
    ui.frames(3);
    const auto picture = ui.picture();
    keep(picture, "editor_assets.png");
    // The image is a white square.
    const ImRect cell = ui.areaOf("square.png", "Files");
    CHECK(pixel(picture, {cell.GetCenter().x, cell.Min.y + cell.GetWidth() * 0.45f}) == std::array{255, 255, 255});

    ui.click("square.png", "Files");
    ui.click("Edit", "MainMenuBar");
    ui.click("Project settings...");
    for (const char* page : {"Rendering", "Resolution", "Physics", "Input"}) {
        ui.click(page, "Pages");
        if (page == std::string("Resolution")) {
            ui.click("##present", "Page");
        }
        for (int i = 0; i < 2 && page != std::string("Resolution"); ++i) {
            ui.click(page == std::string("Input") ? "Add action" : "Add layer", "Page");
            ui.frames(2);
        }
        if (page == std::string("Input")) {
            ui.click("##open", "Page");
        }
        ui.frames(2);
        keep(ui.picture(), std::string("editor_settings_") + page + ".png");
    }
}

namespace {

// Eight tiles of 16 pixels, each with its own colour and a dark corner at the top left.
std::string coloredTiles() {
    dalmatian::Image image{{64, 32}, {}};
    for (int y = 0; y < 32; ++y) {
        for (int x = 0; x < 64; ++x) {
            const int tile = y / 16 * 4 + x / 16;
            const bool corner = x % 16 + y % 16 < 6;
            for (const int part : {tile & 1 ? 255 : 60, tile & 2 ? 230 : 80, tile & 4 ? 240 : 70}) {
                image.pixels.push_back(static_cast<std::byte>(corner ? 20 : part));
            }
            image.pixels.push_back(std::byte{255});
        }
    }
    const auto png = dalmatian::encodePng(image);
    REQUIRE(png.ok());
    return {reinterpret_cast<const char*>(png->data()), png->size()};
}

}  // namespace

TEST_CASE("the Tiles panel shows the palette, and the painted map has its tiles") {
    UiDriver ui(true);
    const std::string project = ui.makeProject();
    REQUIRE(ui.platform().files().writeAtomic(project + "/tiles.png", std::string_view(coloredTiles())).ok());
    ui.start(project);
    REQUIRE(createTileset(ui.document(), "res://", "ground", "res://tiles.png", {16, 16}).ok());
    REQUIRE(createClip(ui.document(), "res://", "walk", "res://tiles.png", {16, 16}).ok());
    REQUIRE(setCollision(ui.document(), "res://ground.tileset", {0, 1, 5}, {.collision = dachshund::Tile::Collision::Full})
                .ok());
    REQUIRE(setCollision(ui.document(), "res://ground.tileset", {6},
                         {dachshund::Tile::Collision::Polygon, {{0, 0}, {16, 0}, {16, 16}}}).ok());
    const auto layer = addTilemap(ui.document(), "res://ground.tileset", {});
    REQUIRE(layer.ok());
    ui.clickTab("Tiles");
    ui.key(ImGuiKey_B);
    const ImRect palette = ui.areaOf("Palette", "Tiles/Tiles");
    const auto tile = [&](int column, int row) {
        return ImVec2{palette.Min.x + palette.GetWidth() * (static_cast<float>(column) + 0.5f) / 4.0f,
                      palette.Min.y + palette.GetHeight() * (static_cast<float>(row) + 0.5f) / 2.0f};
    };
    ui.drag(tile(1, 0), tile(3, 1));
    const auto cell = [&](float x, float y) {
        const Vec2 size = findTilemap(ui.document(), layer->object, layer->component)->usedCellSize();
        return ui.editor().scenePanel().toWindow({(x + 0.5f) * size.x, (y + 0.5f) * size.y});
    };
    ui.drag(cell(-6, 0), cell(3, 0));
    ui.moveTo(cell(-5, 5));
    ui.frames(3);
    const dalmatian::Image painted = ui.picture();
    keep(painted, "tiles.png");
    CHECK(pixel(painted, cell(-6, 0)) == std::array{255, 80, 70});    // tile 1
    CHECK(pixel(painted, cell(-6, -1)) == std::array{255, 80, 240});  // tile 5 below it
    CHECK(pixel(painted, tile(1, 0)) == std::array{255, 80, 70});

    ui.doubleClick("ground.tileset", "Files");
    ui.frames(4);
    ui.clickAt({ui.areaOf("Palette", "Tiles/Collision").Max.x - 60.0f, ui.areaOf("Palette", "Tiles/Collision").Max.y - 9.0f});
    ui.frames(3);
    keep(ui.picture(), "tileset.png");
    ui.doubleClick("walk.anim", "Files");
    ui.frames(6);
    keep(ui.picture(), "animation.png");
}

#if MUTT_DEV

TEST_CASE("the Stats panel draws a graph of the running game") {
    UiDriver ui(true);
    ui.start(ui.makeProject());
    const std::string_view camera[] = {"Camera"};
    REQUIRE(createObject(ui.document(), "Camera", {}, {}, camera).ok());
    ui.key(ImGuiKey_F5);
    ui.clickTab("Stats");
    ui.frames(300);
    ui.moveTo(ui.centerOf("Graph"));
    ui.frames(2);
    ui.click("Objects##corgi/objects");
    ui.frames(2);
    const dalmatian::Image picture = ui.picture();
    keep(picture, "stats.png");
    // Always the same number, on a scale that ends there, so the line is near the top.
    const ImRect graph = ui.areaOf("Graph");
    const float x = graph.Max.x - 150.0f;
    const auto below = pixel(picture, {x, graph.GetCenter().y});
    int different = 0;
    for (float y = graph.Min.y + 1.0f; y < graph.Min.y + 30.0f; ++y) {
        different += pixel(picture, {x, y}) != below ? 1 : 0;
    }
    CHECK(different > 0);
    CHECK(different < 5);

    ui.clickPage("Capture", "Stats");
    ui.frames(2);
    ui.click("Capture###capture", "Stats");
    ui.frames(125);
    ui.click("Frames", "Stats");
    ui.frames(2);
    keep(ui.picture(), "stats-capture.png");
    CHECK(ui.session().profiler.capture().frames.size() == 120);
    ui.clickPage("Resources", "Stats");
    ui.frames(2);
    keep(ui.picture(), "stats-resources.png");
}

#endif

TEST_CASE("the Scene view shows a canvas flat, without the world") {
    UiDriver ui(true);
    ui.start(ui.makeProject());
    const std::string_view sprite[] = {"SpriteRenderer"};
    const std::string_view canvasType[] = {"Canvas"};
    const std::string_view image[] = {"UIImage"};
    const std::string_view text[] = {"UIText"};
    const Id64 box = *createObject(ui.document(), "Box", {}, {}, sprite);
    const Id64 canvas = *createObject(ui.document(), "Menu", {}, {}, canvasType);
    const Id64 panel = *createObject(ui.document(), "Panel", canvas, {}, image);
    const Id64 label = *createObject(ui.document(), "Label", panel, {}, text);
    {
        CommandScope edit(ui.document(), "Picture");
        edit.object(box)
            .set("SpriteRenderer.sprite", collie::AssetPointer(ui.document().world().assets().loadUntyped(
                                              {{}, "res://square.png"}, "Texture", "a test")))
            .set("transform.scale", Vec2{2000, 2000});
        edit.object(panel)
            .set("UIImage.tint", Color{1, 0, 0, 1})
            .set("UIRect.size", Vec2{600, 200})
            .set("UIRect.offset", Vec2{-200, 100});
        edit.object(label).set("UIRect.size", Vec2{500, 80}).set("UIText.text", std::string("Good dog"));
        REQUIRE(edit.commit().ok());
    }
    ui.session().selection.set({panel});
    ui.session().tool = TransformTool::Scale;
    ui.frames(4);
    const dalmatian::Image picture = ui.picture();
    keep(picture, "editor-canvas.png");
    CHECK(pixel(picture, ui.editor().scenePanel().toWindow({-450, 150})) == std::array{255, 0, 0});
    const auto background = pixel(picture, ui.editor().scenePanel().toWindow({333, -222}));
    CHECK(background[0] < 80);  // the box in the world is white
}

TEST_CASE("a font shows its sample text, and animation states show their lists") {
    UiDriver ui(true);
    const std::string folder = ui.makeProject();
    const auto& files = ui.platform().files();
    REQUIRE(files.writeAtomic(folder + "/anta.ttf", files.readText(MUTT_ENGINE_FONT).value()).ok());
    ui.start(folder);
    REQUIRE(createClip(ui.document(), "res://", "walk", "res://square.png", {16, 16}).ok());
    REQUIRE(createStates(ui.document(), "res://", "dog", "res://walk.anim").ok());
    StatesData data = *readStates(ui.document(), "res://dog.states");
    data.states.push_back({"jump", data.states[0].clipReference, std::nullopt, {}});
    using Kind = poodle::AnimationStates::Parameter::Kind;
    using Test = poodle::AnimationStates::Condition::Test;
    data.parameters = {{"speed", Kind::Number, 0.0}, {"grounded", Kind::Bool, 1.0}, {"attack", Kind::Trigger, 0.0}};
    data.states[0].speedFrom = 0;
    data.transitions = {{.from = {}, .to = 1, .when = {{1, Test::Equal, 0.0}, {0, Test::Greater, 0.5}}},
                        {.from = 1, .to = 0, .when = {}, .atEnd = true}};
    REQUIRE(changeStates(ui.document(), "res://dog.states", "Change", data).ok());
    ui.frames(3);
    ui.click("anta.ttf", "Files");
    ui.frames(3);
    const ImRect sample = ui.areaOf("##sample", "Inspector");
    dalmatian::Image picture = ui.picture();
    keep(picture, "editor-font.png");
    int bright = 0;
    for (float y = sample.Max.y + 5.0f; y < sample.Max.y + 60.0f; ++y) {
        for (float x = sample.Min.x; x < sample.Max.x; ++x) {
            bright += pixel(picture, {x, y})[0] > 200 ? 1 : 0;
        }
    }
    CHECK(bright > 200);

    ui.doubleClick("dog.states", "Files");
    ui.frames(3);
    keep(ui.picture(), "editor-states.png");
    CHECK(ui.has("At the end", "Animation/Transitions"));
}

TEST_CASE("the window for exports and its settings can be looked at") {
    UiDriver ui(true);
    const std::string folder = ui.makeProject();
    const auto write = [&](const char* name, std::string_view text) {
        REQUIRE(ui.platform().files().writeAtomic(folder + "/" + name, text).ok());
    };
    write("start.scene", R"({"format": "mutt.scene", "version": 1, "objects": []})");
    write("project.mutt", R"({"format": "mutt.project", "version": 1, "name": "Good Boy", "startScene": "res://start.scene"})");
    EditorHost host;
    host.program = {MUTT_WHIPPET, {}, "the command"};
    ui.start(folder, std::move(host));
    ui.click("Project", "MainMenuBar");
    ui.click("Export...");
    ui.frames(3);
    ui.click("Export game", "Export");
    ui.frames(3);
    REQUIRE(ui.editor().exportWindow().job());
    ui.editor().exportWindow().job()->wait();
    ui.frames(3);
    CHECK(ui.has("Open folder", "Export"));
    keep(ui.picture(), "editor_export.png");
    ui.click("Settings...", "Export");
    ui.frames(3);
    keep(ui.picture(), "editor_settings_Export.png");
}
