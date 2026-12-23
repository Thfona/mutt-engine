#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <fstream>

#include "mutt/shepherd/object_commands.h"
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
    for (const char* page : {"Rendering", "Physics", "Input"}) {
        ui.click(page, "Pages");
        for (int i = 0; i < 2; ++i) {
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
}

#endif
