#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <fstream>

#include "mutt/boxer/character_controller.h"
#include "mutt/dalmatian/camera.h"
#include "mutt/engine/engine.h"
#include "mutt/shepherd/asset_data.h"
#include "mutt/shepherd/object_commands.h"
#include "ui_driver.h"

// Does what docs/wiki/tutorial/first-game.md tells a new user to do, with the same clicks. If this test has to change, the
// tutorial has to change as well.

using namespace mutt;
using namespace mutt::shepherd;
using namespace mutt::shepherd::test;

namespace {

constexpr ImGuiKeyChord ctrl = ImGuiMod_Ctrl;
constexpr ImGuiKeyChord shift = ImGuiMod_Shift;
const std::string folder = MUTT_TUTORIAL_FOLDER;

// The pictures in the tutorial are copies of these. Copy them again when the editor looks different.
void keep(const dalmatian::Image& image, const std::string& name) {
    std::filesystem::create_directories(MUTT_OUTPUT_FOLDER);
    const auto png = dalmatian::encodePng(image);
    REQUIRE(png.ok());
    std::ofstream(std::string(MUTT_OUTPUT_FOLDER) + "/tutorial-" + name, std::ios::binary)
        .write(reinterpret_cast<const char*>(png->data()), static_cast<std::streamsize>(png->size()));
}

std::string scriptOfTheTutorial() {
    std::ifstream file(folder + "/first-game.md", std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(file), {}};
    const std::string opening = "```lua\n";
    const std::size_t begin = text.find(opening);
    REQUIRE(begin != std::string::npos);
    const std::size_t end = text.find("```", begin + opening.size());
    REQUIRE(end != std::string::npos);
    return text.substr(begin + opening.size(), end - begin - opening.size());
}

}  // namespace

TEST_CASE("the tutorial leads from an empty project to a character that runs and jumps") {
    UiDriver ui(true);
    const auto& files = ui.platform().files();
    const std::string project = ui.path("First Game");
    ui.start();

    // 1. Create a project
    ui.click("New project...");
    ui.fill("##name", "First Game", "New project");
    ui.fill("##folder", project, "New project");
    ui.click("Create", "New project");
    ui.frames(4);

    // 2. Import the pictures
    ui.platform().push(newfoundland::FilesDroppedEvent{{folder + "/images/dog.png", folder + "/images/tiles.png"}, {}});
    ui.frames(3);

    // 3. Make a tileset
    ui.click("tiles.png", "Files");
    ui.click("+", "Assets");
    ui.click("Tileset");
    ui.click("Create", "Name of the file");
    ui.frames(3);
    ui.doubleClick("tiles.tileset", "Files");
    ui.frames(4);
    const auto tile = [&](const char* page, int column) {
        const ImRect area = ui.areaOf("Palette", page);
        return ImVec2{area.Min.x + area.GetWidth() * (static_cast<float>(column) + 0.5f) / 4.0f,
                      area.Min.y + area.GetHeight() * 0.25f};
    };
    for (int column = 0; column < 4; ++column) {
        ui.clickAt(tile("Tiles/Collision", column));
    }
    const TilesetData tileset = readTileset(ui.document(), "res://tiles.tileset").value();
    REQUIRE(tileset.tiles.size() == 4);

    // 4. Paint a level
    ui.clickPage("Paint", "Tiles");
    ui.click("##tileset", "Tiles");
    ui.click("res://tiles.tileset");
    ui.click("Create tilemap");
    ui.frames(2);
    const auto cell = [&](int x, int y) {
        return ui.editor().scenePanel().toWindow({static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f});
    };
    ui.clickAt(tile("Tiles/Tiles", 0));
    ui.drag(cell(-7, -2), cell(6, -2));
    ui.clickAt(tile("Tiles/Tiles", 1));
    ui.drag(cell(-7, -3), cell(6, -3));
    ui.clickAt(tile("Tiles/Tiles", 3));
    ui.drag(cell(-6, 1), cell(-4, 1));
    ui.drag(cell(3, 1), cell(5, 1));
    ui.key(ImGuiKey_Escape);
    ui.frames(2);
    keep(ui.picture(), "level.png");

    // 5. Add the dog
    ui.drag(ui.centerOf("dog.png", "Files"), ui.editor().scenePanel().toWindow({0, 0}));
    ui.frames(3);
    ui.clickTab("Inspector");
    ui.reveal("Add component", "Inspector");
    ui.click("Add component", "Inspector");
    ui.type("character");
    ui.click("Character Controller", "List");
    ui.frames(3);
    ui.reveal("Add component", "Inspector");
    ui.frames(2);
    REQUIRE(ui.find("dog").hasComponent<boxer::CharacterController>());
    const auto body = [&] { return ui.find("dog").getComponent<boxer::CharacterController>(); };
    ui.fillNumber("##X", 5, "0.7", "Inspector");
    ui.fillNumber("##Y", 5, "1", "Inspector");
    CHECK(body()->size() == Vec2(0.7f, 1.0f));

    // 6. Choose the keys
    ui.click("Edit", "MainMenuBar");
    ui.click("Project settings...");
    ui.frames(2);
    ui.click("Input", "Pages");
    ui.click("Add action", "Page");
    ui.frames(2);
    ui.fill("##action", "move", "Page");
    ui.key(ImGuiKey_Enter);
    ui.click("##open", "Page");
    ui.click("Type", "Page");
    ui.click("axis");
    ui.click("Add pair", "Page");
    ui.click("Add action", "Page");
    ui.frames(2);
    ui.clickLast("##action", "Page");
    ui.key(ctrl | ImGuiKey_A);
    ui.type("jump");
    ui.key(ImGuiKey_Enter);
    ui.frames(2);
    keep(ui.picture(), "input.png");
    // The first action is still unfolded, so the arrow of the second one is the last.
    ui.clickLast("##open", "Page");
    ui.clickLast("Press a key", "Page");
    ui.platform().push(newfoundland::KeyEvent{newfoundland::Key::Space, true});
    ui.platform().push(newfoundland::KeyEvent{newfoundland::Key::Space, false});
    ui.frames(3);
    CHECK(ui.session().engine().project().section("input") == collie::parse(R"({"actions": {
        "move": {"type": "axis", "bindings": [{"negative": "key:Left", "positive": "key:Right"}]},
        "jump": {"type": "button", "bindings": ["key:Space"]}}})").value());
    const ImRect settings = ImGui::FindWindowByName("Project settings")->TitleBarRect();
    ui.clickAt({settings.Max.x - 14.0f, settings.GetCenter().y});
    ui.frames(2);

    // 7. Write the script
    ui.click("scripts", "Folders");
    ui.click("+", "Assets");
    ui.click("Script");
    ui.fill("##name", "player", "Name of the file");
    ui.click("Create", "Name of the file");
    ui.frames(3);
    REQUIRE(files.writeAtomic(project + "/scripts/player.lua", std::string_view(scriptOfTheTutorial())).ok());
    ui.frames(200);
    ui.click("dog###object", "Hierarchy");
    ui.reveal("Add component", "Inspector");
    ui.click("Add component", "Inspector");
    ui.type("player");
    ui.click("res://scripts/player.lua", "List");
    ui.frames(3);

    // 8. Play
    ui.key(ctrl | ImGuiKey_S);
    ui.frames(3);
    CHECK_FALSE(ui.document().isChanged());
    ui.key(ImGuiKey_F5);
    ui.frames(90);
    REQUIRE(ui.session().game());
    const auto dog = [&] { return ui.session().game()->scene().find("dog"); };
    const auto place = [&] { return dog()->transform().position(); };
    const auto press = [&](newfoundland::Key key, bool down) { ui.platform().push(newfoundland::KeyEvent{key, down}); };
    CHECK(dog()->getComponent<boxer::CharacterController>()->grounded());
    const Vec2 start = place();
    press(newfoundland::Key::Right, true);
    ui.frames(30);
    keep(ui.picture(), "game.png");
    CHECK(place().x > start.x + 2.0f);
    press(newfoundland::Key::Right, false);
    ui.frames(5);
    press(newfoundland::Key::Space, true);
    ui.frames(20);
    press(newfoundland::Key::Space, false);
    CHECK(place().y > start.y + 1.5f);
    ui.frames(80);
    CHECK(dog()->getComponent<boxer::CharacterController>()->grounded());
    // Running back and jumping leads onto the platform on the left, as the text promises.
    press(newfoundland::Key::Left, true);
    ui.frames(35);
    press(newfoundland::Key::Space, true);
    ui.frames(60);
    CHECK(place().y == Catch::Approx(start.y + 3.0f).margin(0.05));
    CHECK(dog()->getComponent<boxer::CharacterController>()->grounded());
    press(newfoundland::Key::Space, false);
    press(newfoundland::Key::Left, false);
    ui.key(shift | ImGuiKey_Escape);
    ui.frames(3);
    CHECK_FALSE(ui.session().game());

    // 9. Let the camera follow
    ui.click("Camera###object", "Hierarchy");
    ui.frames(2);
    ui.reveal("##reference", "Inspector");
    ui.click("##reference", "Inspector");
    ui.click("dog", "Combo");
    ui.frames(2);
    CHECK(ui.find("Camera").getComponent<dalmatian::Camera>()->follow() == ui.find("dog").handle());
    ui.key(ctrl | ImGuiKey_S);
    ui.frames(3);

    for (const auto& message : ui.log().messages()) {
        INFO(message.text);
        CHECK(message.severity < beagle::Severity::Warning);
    }
    CHECK(ui.editor().notices().list().empty());
    ui.stop();
}
