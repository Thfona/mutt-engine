#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <format>

#include "headless_editor.h"
#include "mutt/beagle/log.h"
#include "mutt/dalmatian/rendering_service.h"
#include "mutt/dalmatian/sprite_renderer.h"
#include "mutt/engine/engine.h"
#include "mutt/shepherd/asset_commands.h"
#include "ui_driver.h"

using namespace mutt;
using namespace mutt::shepherd;
using namespace mutt::shepherd::test;
using Catch::Approx;
using Paths = std::vector<std::string>;

namespace {

constexpr ImGuiKeyChord ctrl = ImGuiMod_Ctrl;

struct AssetsUi : UiDriver {
    AssetsUi() { start(makeProject()); }

    const newfoundland::FileSystem& files() { return platform().files(); }
    std::string full(const std::string& file) { return path("game/" + file); }
    bool exists(const std::string& file) { return files().isFile(full(file)); }
    std::string read(const std::string& file) { return files().readText(full(file)).value(); }
    void write(const std::string& file, std::string_view text) {
        REQUIRE(files().writeAtomic(full(file), text).ok());
        // It counts once it has not changed between two checks.
        frames(200);
    }
    collie::Value section(const char* name) { return session().engine().project().section(name); }
    // Creates something from the menu of the panel.
    void create(const char* what, const char* name) {
        click("+", "Assets");
        click(what);
        fill("##name", name, "Name of the file");
        click("Create", "Name of the file");
        frames(2);
    }
    void openSettings(const char* page) {
        click("Edit", "MainMenuBar");
        click("Project settings...");
        frames(2);
        click(page, "Pages");
    }
};

}  // namespace

TEST_CASE("a Tiled map is imported, changed, and imported again") {
    AssetsUi ui;
    const auto map = [](int tile) {
        return std::format(R"({{"type": "map", "orientation": "orthogonal", "infinite": false, "width": 1, "height": 1,
            "tilewidth": 32, "tileheight": 32, "layers": [{{"id": 1, "name": "Ground", "type": "tilelayer", "data": [{}]}},
              {{"id": 2, "name": "Sky", "type": "imagelayer"}}],
            "tilesets": [{{"firstgid": 1, "name": "Tiles", "image": "game/square.png", "imagewidth": 32, "imageheight": 32,
              "columns": 1, "tilecount": 1, "tilewidth": 32, "tileheight": 32}}]}})", tile);
    };
    const auto save = [&](const std::string& text) {
        REQUIRE(ui.files().writeAtomic(ui.path("cave.tmj"), std::string_view(text)).ok());
    };
    save(map(5));
    ui.click("+", "Assets");
    ui.click("Import Tiled map...");
    ui.frames(2);
    // This system has no dialog, so the path is typed.
    ui.click("Choose...", "Import Tiled map");
    ui.frames(2);
    ui.fill("##map", ui.path("cave.tmj"), "Import Tiled map");
    ui.click("Import", "Import Tiled map");
    CHECK(ui.has("Import", "Import Tiled map"));  // because there is no tile 5
    CHECK_FALSE(ui.exists("cave.prefab"));
    save(map(1));
    ui.click("Import", "Import Tiled map");
    ui.frames(2);
    CHECK_FALSE(ui.has("Import", "Import Tiled map"));
    CHECK(ui.exists("cave.prefab"));
    CHECK(ui.exists("Tiles.tileset"));
    CHECK(ui.session().selectedAssets == Paths{"res://cave.prefab"});
    REQUIRE(ui.editor().notices().list().size() == 1);
    CHECK(ui.editor().notices().list().front().text.find("image layers") != std::string::npos);

    const std::string imported = ui.read("cave.prefab");
    save(map(0));
    ui.rightClick("cave.prefab", "Files");
    ui.click("Import again");
    ui.frames(3);
    CHECK(ui.read("cave.prefab") != imported);

    // A file that someone changed is only replaced after a question.
    ui.write("cave.prefab", imported + "\n");
    ui.rightClick("cave.prefab", "Files");
    ui.click("Import again");
    ui.frames(3);
    CHECK(ui.read("cave.prefab") == imported + "\n");
    ui.click("Replace", "Import Tiled map");
    ui.frames(3);
    CHECK(ui.read("cave.prefab") != imported + "\n");
    ui.key(ctrl | ImGuiKey_Z);
    CHECK(ui.read("cave.prefab") == imported + "\n");
}

TEST_CASE("files are created, renamed, moved by dragging, and deleted in the Assets panel") {
    AssetsUi ui;
    ui.create("Script", "player");
    CHECK(ui.exists("player.lua"));
    CHECK(ui.session().selectedAssets == Paths{"res://player.lua"});

    ui.key(ImGuiKey_F2);
    ui.fill("##name", "hero", "Name of the file");
    ui.key(ImGuiKey_Enter);
    CHECK(ui.exists("hero.lua"));
    CHECK(ui.session().selectedAssets == Paths{"res://hero.lua"});

    ui.drag(ui.centerOf("hero.lua", "Files"), ui.centerOf("scripts", "Files"));
    ui.frames(2);
    CHECK(ui.exists("scripts/hero.lua"));
    CHECK(ui.exists("scripts/hero.lua.meta"));
    ui.doubleClick("scripts", "Files");
    ui.click("hero.lua", "Files");
    ui.key(ImGuiKey_Delete);
    CHECK(ui.has("Delete", "Delete files"));
    CHECK(ui.exists("scripts/hero.lua"));
    ui.click("Delete", "Delete files");
    ui.frames(2);
    CHECK_FALSE(ui.exists("scripts/hero.lua"));

    ui.key(ctrl | ImGuiKey_Z);
    CHECK(ui.exists("scripts/hero.lua"));
    ui.key(ctrl | ImGuiKey_Z);
    ui.key(ctrl | ImGuiKey_Z);
    CHECK(ui.exists("player.lua"));
    CHECK_FALSE(ui.document().isChanged());
    CHECK(ui.log().warningCount() == 0);
    CHECK(ui.log().errorCount() == 0);
}

TEST_CASE("a name that cannot be used is explained, and the dialog stays open") {
    AssetsUi ui;
    ui.create("Folder", "scenes");
    CHECK(ui.has("##name", "Name of the file"));
    ui.fill("##name", "a:b", "Name of the file");
    ui.click("Create", "Name of the file");
    CHECK(ui.has("##name", "Name of the file"));
    ui.key(ImGuiKey_Escape);
    CHECK_FALSE(ui.has("##name", "Name of the file"));
    CHECK(ui.document().history().nextUndo() == nullptr);
}

TEST_CASE("an image is dragged into the scene, and a tileset is cut from it") {
    AssetsUi ui;
    const Vec2 place{2, 1};
    ui.drag(ui.centerOf("square.png", "Files"), ui.editor().scenePanel().toWindow(place));
    ui.frames(2);
    const auto& square = ui.find("square");
    CHECK(square.transform().position().x == Approx(place.x).margin(0.05));
    CHECK(square.transform().position().y == Approx(place.y).margin(0.05));
    CHECK(square.getComponent<dalmatian::SpriteRenderer>()->sprite().path() == "res://square.png");
    CHECK(ui.session().selectedAssets.empty());

    // The selected image is suggested.
    ui.click("square.png", "Files");
    CHECK(ui.session().selection.empty());
    ui.create("Tileset", "ground");
    CHECK(ui.exists("ground.tileset"));
    CHECK(ui.session().engine().assets().typeOf("res://ground.tileset") == "Tileset");
}

TEST_CASE("import settings are changed in the Inspector and undone") {
    AssetsUi ui;
    ui.click("square.png", "Files");
    ui.click("##choice", "Inspector");
    ui.click("linear");
    ui.frames(2);
    CHECK(ui.read("square.png.meta").find("\"linear\"") != std::string::npos);
    ui.key(ctrl | ImGuiKey_Z);
    CHECK(ui.read("square.png.meta").find("\"linear\"") == std::string::npos);
}

TEST_CASE("files that are dropped on the window are imported into the folder that is shown") {
    AssetsUi ui;
    const std::string outside = ui.path("outside.png");
    REQUIRE(ui.files().writeAtomic(outside, std::string_view(whiteSquare())).ok());
    REQUIRE(ui.files().writeAtomic(ui.path("notes.doc"), std::string_view("x")).ok());
    ui.click("scripts", "Folders");
    ui.platform().push(newfoundland::FilesDroppedEvent{{outside, ui.path("notes.doc")}, {}});
    ui.frames(3);
    CHECK(ui.exists("scripts/outside.png"));
    CHECK(ui.session().selectedAssets == Paths{"res://scripts/outside.png"});
    REQUIRE(ui.editor().notices().list().size() == 1);
    CHECK(ui.editor().notices().list().front().text.find("notes.doc") != std::string::npos);
}

TEST_CASE("what uses a file is shown before it is deleted") {
    AssetsUi ui;
    ui.drag(ui.centerOf("square.png", "Files"), ui.editor().scenePanel().toWindow({0, 0}));
    ui.frames(2);
    ui.click("square.png", "Files");
    ui.key(ImGuiKey_Delete);
    CHECK(ui.has("res://scenes/main.scene", "Users"));
    ui.click("Cancel", "Delete files");
    CHECK(ui.exists("square.png"));

    ui.rightClick("square.png", "Files");
    ui.click("Find uses");
    ui.click("res://scenes/main.scene", "Users");
    ui.frames(2);
    CHECK(ui.session().selectedAssets == Paths{"res://scenes/main.scene"});
}

TEST_CASE("an asset is found by its name with Ctrl+P") {
    AssetsUi ui;
    ui.key(ctrl | ImGuiKey_P);
    ui.type("main");
    ui.key(ImGuiKey_Enter);
    ui.frames(2);
    CHECK(ui.session().selectedAssets == Paths{"res://scenes/main.scene"});
    CHECK(ui.has("main.scene", "Files"));
}

TEST_CASE("scripts open in the program that the user has set, at the line of a message") {
    AssetsUi ui;
    ui.create("Script", "player");
    ui.doubleClick("player.lua", "Files");
    CHECK(ui.platform().openedFiles() == Paths{ui.full("player.lua")});

    ui.click("Edit", "MainMenuBar");
    ui.click("Preferences...");
    ui.fill("##command", "code -g {file}:{line}", "Preferences");
    ui.key(ImGuiKey_Enter);
    MUTT_LOG_INFO("test", "res://player.lua:7: a mistake");
    ui.clickTab("Log");
    ui.fill("##search", "a mistake", "Log");
    ui.frames(2);
    const ImRect messages = ui.areaOf("##search", "Log");
    ui.clickAt({messages.Min.x, messages.Max.y + 20.0f});
    ui.frames(2);
    CHECK(ui.platform().commands() == std::vector<Paths>{{"code", "-g", ui.full("player.lua") + ":7"}});
    CHECK(ui.session().selectedAssets == Paths{"res://player.lua"});
    ui.stop();
    CHECK(loadPreferences(ui.files(), ui.path("user")).scriptCommand == "code -g {file}:{line}");
}

TEST_CASE("layers are added, renamed, and removed in the project settings") {
    AssetsUi ui;
    ui.openSettings("Rendering");
    ui.click("Add layer", "Page");
    ui.frames(2);
    CHECK(ui.section("rendering") == collie::parse(R"({"layers": ["default", "layer"]})").value());
    const ImRect first = ui.areaOf("##layer", "Page");
    ui.clickAt(first.GetCenter());
    ui.key(ctrl | ImGuiKey_A);
    ui.type("back");
    // Nothing is renamed while the user is typing.
    CHECK(namedChoices(ui.session().engine(), "renderLayers") == Paths{"default", "layer"});
    ui.key(ImGuiKey_Enter);
    ui.frames(2);
    CHECK(namedChoices(ui.session().engine(), "renderLayers") == Paths{"back", "layer"});
    CHECK(currentChoice(ui.session().engine(), "renderLayers", "default") == "back");
    ui.click("x", "Page");
    ui.frames(2);
    CHECK(namedChoices(ui.session().engine(), "renderLayers") == Paths{"layer"});
    for (int i = 0; i < 3; ++i) {
        ui.key(ctrl | ImGuiKey_Z);
    }
    CHECK(ui.section("rendering") == collie::Value(collie::Object()));
    CHECK(ui.log().errorCount() == 0);
}

TEST_CASE("a drawing layer is sorted by height with a click") {
    AssetsUi ui;
    ui.openSettings("Rendering");
    ui.click("Sort by height", "Page");
    ui.frames(2);
    CHECK(ui.section("rendering") == collie::parse(R"({"layers": [{"name": "default", "sort": "vertical"}]})").value());
    ui.click("Add layer", "Page");
    ui.frames(2);
    CHECK(namedChoices(ui.session().engine(), "renderLayers") == Paths{"default", "layer"});
    ui.key(ctrl | ImGuiKey_Z);
    ui.click("Sort by height", "Page");
    ui.frames(2);
    CHECK(ui.section("rendering") == collie::parse(R"({"layers": ["default"]})").value());
    CHECK(ui.log().errorCount() == 0);
}

TEST_CASE("a drawing layer is left out of the lighting with a click") {
    AssetsUi ui;
    ui.openSettings("Rendering");
    ui.click("Lit", "Page");
    ui.frames(2);
    CHECK(ui.section("rendering") == collie::parse(R"({"layers": [{"name": "default", "lit": false}]})").value());
    ui.click("Lit", "Page");
    ui.frames(2);
    CHECK(ui.section("rendering") == collie::parse(R"({"layers": ["default"]})").value());
    CHECK(ui.log().errorCount() == 0);
}

TEST_CASE("collision layers are switched off for each other in a grid") {
    AssetsUi ui;
    ui.openSettings("Physics");
    ui.click("Add layer", "Page");
    ui.frames(3);
    ui.click("##layer and default", "Page");
    ui.frames(2);
    CHECK(ui.section("physics") ==
          collie::parse(R"({"layers": ["default", "layer"], "ignore": [["layer", "default"]]})").value());
}

TEST_CASE("an action gets its input by pressing a key") {
    AssetsUi ui;
    ui.openSettings("Input");
    ui.click("Add action", "Page");
    ui.frames(2);
    ui.click("##open", "Page");
    ui.click("Press a key", "Page");
    ui.platform().push(newfoundland::KeyEvent{newfoundland::Key::Space, true});
    ui.frames(3);
    CHECK(ui.section("input") ==
          collie::parse(R"({"actions": {"action": {"type": "button", "bindings": ["key:Space"]}}})").value());
    // The dialog is closed, and further keys do nothing.
    ui.platform().push(newfoundland::KeyEvent{newfoundland::Key::A, true});
    ui.frames(3);
    CHECK(ui.section("input").asObject()->size() == 1);
    CHECK_FALSE(ui.has("Cancel"));

    ui.click("Remove", "Page");
    ui.frames(2);
    CHECK(ui.section("input").asObject()->find("actions")->asObject()->empty());
}

TEST_CASE("the size of the window is a number that is dragged in one step") {
    AssetsUi ui;
    ui.openSettings("Window");
    const ImVec2 field = ui.centerOf("##number", "Page");
    ui.drag(field, {field.x + 60.0f, field.y});
    ui.frames(2);
    REQUIRE(ui.document().history().nextUndo());
    CHECK(ui.document().history().commandCount() == 1);
    CHECK(ui.session().windowShape().width > 1280);
    ui.key(ctrl | ImGuiKey_Z);
    CHECK(ui.session().windowShape().width == 1280);
}

TEST_CASE("files can be changed and undone while a game runs") {
    AssetsUi ui;
    ui.key(ImGuiKey_F5);
    ui.frames(3);
    REQUIRE(ui.session().game());
    ui.create("Folder", "art");
    CHECK(ui.files().isFolder(ui.full("art")));
    ui.click("Edit", "MainMenuBar");
    ui.click("Undo Create art###undo", "");
    ui.frames(2);
    CHECK_FALSE(ui.files().isFolder(ui.full("art")));
    CHECK(ui.session().game());
}

TEST_CASE("the resolution of the game is set on its page, and shows what a camera sees") {
    AssetsUi ui;
    ui.openSettings("Resolution");
    ui.click("##present", "Page");
    ui.frames(2);
    ui.click("##choice", "Page");
    ui.click("letterbox");
    ui.frames(2);
    const collie::Value rendering = ui.section("rendering");
    const collie::Value* resolution = rendering.asObject()->find("resolution");
    REQUIRE(resolution);
    REQUIRE(resolution->asObject()->find("mode"));
    CHECK(*resolution->asObject()->find("mode") == collie::Value("letterbox"));
    const auto layout = ui.document().world().service<dalmatian::RenderingService>()->layoutFor({2560, 1080});
    CHECK(layout.picture == dalmatian::PixelSize{1920, 1080});

    ui.key(ctrl | ImGuiKey_Z);
    ui.key(ctrl | ImGuiKey_Z);
    ui.frames(2);
    const collie::Value before = ui.section("rendering");
    CHECK_FALSE((before.asObject() && before.asObject()->contains("resolution")));
}

TEST_CASE("the default font of the game and the fallbacks of a font are chosen from lists") {
    AssetsUi ui;
    const std::string font = ui.files().readText(MUTT_ENGINE_FONT).value();
    ui.write("title.ttf", font);
    ui.write("other.ttf", font);
    ui.openSettings("Rendering");
    ui.click("##asset", "Page");
    ui.click("res://title.ttf");
    ui.frames(3);
    const collie::Value rendering = ui.section("rendering");
    REQUIRE(rendering.asObject()->find("defaultFont"));
    CHECK(collie::readAssetReference(*rendering.asObject()->find("defaultFont"))->path == "res://title.ttf");
    ui.key(ImGuiKey_Escape);

    ui.click("other.ttf", "Files");
    ui.click("Add", "Inspector");
    ui.frames(2);
    ui.click("##asset", "Inspector");
    ui.click("res://title.ttf");
    ui.frames(3);
    CHECK(ui.read("other.ttf.meta").find("res://title.ttf") != std::string::npos);
    CHECK(ui.editor().notices().list().empty());
}
