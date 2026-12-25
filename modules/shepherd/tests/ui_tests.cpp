#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <fstream>

#include "mutt/basset/audio_source.h"
#include "mutt/dalmatian/camera.h"
#include "mutt/dalmatian/particle_emitter.h"
#include "mutt/dalmatian/sprite_renderer.h"
#include "mutt/engine/engine.h"
#include "mutt/greyhound/window_service.h"
#include "mutt/shepherd/preferences.h"
#include "mutt/shepherd/object_commands.h"
#include "mutt/terrier/headless_engine.h"
#include "headless_editor.h"
#include "ui_driver.h"

using namespace mutt;
using namespace mutt::shepherd;
using namespace mutt::shepherd::test;
using Catch::Approx;
using Names = std::vector<std::string>;

namespace {

constexpr ImGuiKeyChord ctrl = ImGuiMod_Ctrl;
constexpr ImGuiKeyChord shift = ImGuiMod_Shift;

Names rootNames(Document& document) {
    Names names;
    for (const auto& root : document.scene().roots()) {
        names.push_back(root->name());
    }
    return names;
}

Names selectedNames(ui::Session& session) {
    Names names;
    for (const Id64 id : session.selection.existing(session.document())) {
        names.push_back(session.document().find(id)->name());
    }
    return names;
}

// Adds a square with a side of one unit, without using the interface.
Id64 addSquare(UiDriver& ui, const std::string& name, Vec2 position) {
    const std::string_view components[] = {"SpriteRenderer"};
    const auto id = createObject(ui.document(), name, {}, position, components);
    REQUIRE(id.ok());
    CommandScope edit(ui.document(), "Picture");
    edit.object(*id).set("SpriteRenderer.sprite",
                         collie::AssetPointer(ui.document().world().assets().loadUntyped({{}, "res://square.png"},
                                                                                         "Texture", "a test")));
    REQUIRE(edit.commit().ok());
    ui.frames(2);
    return *id;
}

ImVec2 at(UiDriver& ui, Vec2 world) { return ui.editor().scenePanel().toWindow(world); }

}  // namespace

// The goal of this stage: a simple scene is built by hand and runs as a game.
TEST_CASE("a person can create a project, build a scene, save it, and run it") {
    UiDriver ui;
    ui.start();
    ui.click("New project...");
    ui.fill("##name", "First Game", "New project");
    ui.fill("##folder", ui.path("first"), "New project");
    ui.click("Create", "New project");
    ui.frames(4);
    CHECK(rootNames(ui.document()) == Names{"Camera"});
    REQUIRE(ui.platform().files().writeAtomic(ui.path("first/square.png"),
                                              std::string_view(whiteSquare())).ok());
    REQUIRE(ui.session().engine().assets().openIndex(labrador::IndexSource::Scan).ok());

    // An object with a name, a sprite, and an image.
    ui.click("+", "Hierarchy");
    ui.click("Sprite");
    ui.frames(3);
    ui.key(ctrl | ImGuiKey_A);
    ui.type("Hero");
    ui.key(ImGuiKey_Enter);
    REQUIRE(ui.find("Hero").hasComponent<dalmatian::SpriteRenderer>());
    ui.click("##asset", "Inspector");
    ui.click("res://square.png");
    CHECK(ui.find("Hero").getComponent<dalmatian::SpriteRenderer>()->sprite().path() == "res://square.png");

    // Dragged to the right with the handle, and placed exactly with the number fields.
    ui.drag(at(ui, {0, 0}), at(ui, {3, 0}));
    CHECK(ui.find("Hero").transform().position().x == Approx(3).margin(0.05));
    const Id64 hero = ui.find("Hero").fileId();
    ui.doubleClick("##X", "Inspector");
    ui.key(ctrl | ImGuiKey_A);
    ui.type("2.5");
    ui.key(ImGuiKey_Enter);
    CHECK(ui.find("Hero").transform().position().x == 2.5f);

    ui.reveal("Add component", "Inspector");
    ui.click("Add component", "Inspector");
    ui.type("box");
    ui.click("Box Collider", "List");
    CHECK(ui.document().find(hero)->allComponents().size() == 3);

    ui.key(ctrl | ImGuiKey_S);
    ui.frames(3);
    CHECK_FALSE(ui.document().isChanged());
    CHECK(ui.log().warningCount() == 0);
    CHECK(ui.log().errorCount() == 0);
    ui.stop();

    terrier::HeadlessEngine game({.projectFolder = ui.path("first")});
    game.loadScene(game.engine().project().startScene);
    game.run(10);
    REQUIRE(game.find("Hero"));
    CHECK(game.find("Hero")->transform().worldPosition() == Vec2{2.5f, 0});
    CHECK(game.log().errorCount() == 0);
}

TEST_CASE("the editor remembers its projects, scene, and view") {
    UiDriver ui;
    const std::string project = ui.makeProject();
    ui.start(project);
    ui.moveTo(at(ui, {2, 1}));
    ui.wheel(3);
    const float height = ui.session().state.viewHeight;
    CHECK(height < 12.0f);
    ui.stop();

    ui.start();
    REQUIRE_FALSE(ui.editor().session());
    ui.click("##project", "Start");
    ui.frames(3);
    CHECK(ui.session().engine().project().folder == project);
    CHECK(ui.session().state.viewHeight == height);
    CHECK(ui.document().path() == "res://scenes/main.scene");
}

TEST_CASE("zooming keeps the point under the pointer, and dragging moves the view with it") {
    UiDriver ui;
    ui.start(ui.makeProject());
    const ImVec2 pointer{800, 300};
    const Vec2 world = ui.editor().scenePanel().toWorld(pointer);
    const auto checkAt = [&](ImVec2 expected) {
        CHECK(at(ui, world).x == Approx(expected.x).margin(0.01));
        CHECK(at(ui, world).y == Approx(expected.y).margin(0.01));
    };
    ui.moveTo(pointer);
    ui.wheel(4);
    checkAt(pointer);

    const ImVec2 other{900, 260};
    ui.drag(pointer, other, 2);
    checkAt(other);

    ui.hold(ImGuiKey_Space, true);
    ui.drag(other, pointer);
    ui.hold(ImGuiKey_Space, false);
    checkAt(pointer);
}

TEST_CASE("objects are selected by clicking and with a box") {
    UiDriver ui;
    ui.start(ui.makeProject());
    addSquare(ui, "Back", {3, 2});
    addSquare(ui, "Front", {3.25f, 2});
    addSquare(ui, "Far", {-4, 2});
    ui.key(ImGuiKey_Q);

    ui.clickAt(at(ui, {3, 2}));
    CHECK(selectedNames(ui.session()) == Names{"Front"});
    ui.clickAt(at(ui, {3, 2}));
    CHECK(selectedNames(ui.session()) == Names{"Back"});
    ui.clickAt(at(ui, {0, 4}));
    CHECK(selectedNames(ui.session()).empty());

    ui.clickAt(at(ui, {-4, 2}));
    ui.hold(ImGuiMod_Shift, true);
    ui.clickAt(at(ui, {3.5f, 2}));
    CHECK(selectedNames(ui.session()) == Names{"Far", "Front"});
    ui.clickAt(at(ui, {-4, 2}));
    CHECK(selectedNames(ui.session()) == Names{"Front"});
    ui.hold(ImGuiMod_Shift, false);

    ui.drag(at(ui, {-5, 3}), at(ui, {4, 1}));
    CHECK(selectedNames(ui.session()).size() == 3);
    ui.key(ImGuiKey_F);
    CHECK(ui.session().state.viewPosition == Vec2{-0.375f, 2});
}

TEST_CASE("a handle drag can be given up, and Ctrl reverses snapping") {
    UiDriver ui;
    ui.start(ui.makeProject());
    addSquare(ui, "Box", {0, 2});
    ui.clickAt(at(ui, {0, 2}));
    const auto text = ui.document().text().value();

    ui.moveTo(at(ui, {0, 2}));
    ui.button(0, true);
    ui.moveTo(at(ui, {2, 3}));
    CHECK(ui.find("Box").transform().position().x > 1.5f);
    ui.key(ctrl | ImGuiKey_Z);  // does nothing during the drag
    CHECK(ui.find("Box").transform().position().x > 1.5f);
    ui.key(ImGuiKey_Escape);
    ui.button(0, false);
    CHECK(ui.document().text().value() == text);

    ui.hold(ImGuiMod_Ctrl, true);
    ui.drag(at(ui, {0, 2}), at(ui, {1.1f, 2.9f}));
    ui.hold(ImGuiMod_Ctrl, false);
    CHECK(ui.find("Box").transform().position() == Vec2{1, 3});
    ui.key(ctrl | ImGuiKey_Z);
    CHECK(ui.document().text().value() == text);
}

TEST_CASE("dragging a number is one step that can be undone or given up") {
    UiDriver ui;
    ui.start(ui.makeProject());
    addSquare(ui, "Box", {0, 2});
    ui.click("Box", "Hierarchy");
    const std::size_t commands = ui.document().history().commandCount();
    const ImVec2 field = ui.centerOf("##X", "Inspector");
    ui.drag(field, {field.x + 60, field.y});
    CHECK(ui.find("Box").transform().position().x > 0.5f);
    CHECK(ui.document().history().commandCount() == commands + 1);
    ui.key(ctrl | ImGuiKey_Z);
    CHECK(ui.find("Box").transform().position() == Vec2{0, 2});

    ui.moveTo(field);
    ui.button(0, true);
    ui.moveTo({field.x + 60, field.y});
    CHECK(ui.find("Box").transform().position().x > 0.5f);
    ui.key(ImGuiKey_Escape);
    ui.button(0, false);
    CHECK(ui.find("Box").transform().position() == Vec2{0, 2});
    CHECK_FALSE(ui.document().history().nextUndo()->name.starts_with("Change"));
    CHECK(ui.document().history().nextRedo());  // what was undone before can still be redone
}

TEST_CASE("text is kept when the user goes on with something else") {
    UiDriver ui;
    ui.start(ui.makeProject());
    addSquare(ui, "Box", {0, 2});
    ui.click("Box", "Hierarchy");
    ui.fill("##name", "Crate", "Inspector");
    ui.click("Camera", "Hierarchy");
    CHECK(rootNames(ui.document()) == Names{"Camera", "Crate"});
    CHECK(selectedNames(ui.session()) == Names{"Camera"});

    ui.fill("##name", "Eye", "Inspector");
    ui.key(ctrl | ImGuiKey_S);
    ui.frames(3);
    CHECK_FALSE(ui.document().isChanged());
    CHECK(ui.platform().files().readText(ui.path("game/scenes/main.scene")).value().find("\"Eye\"") !=
          std::string::npos);
}

TEST_CASE("the Hierarchy renames, reorders, and reparents") {
    UiDriver ui;
    ui.start(ui.makeProject());
    addSquare(ui, "A", {1, 0});
    addSquare(ui, "B", {2, 0});
    ui.click("A", "Hierarchy");
    ui.key(ImGuiKey_F2);
    ui.type("First");
    ui.key(ImGuiKey_Enter);
    CHECK(rootNames(ui.document()) == Names{"Camera", "First", "B"});

    const ImRect camera = ui.areaOf("Camera", "Hierarchy");
    ui.drag(ui.centerOf("B", "Hierarchy"), {camera.GetCenter().x, camera.Min.y + 2});
    CHECK(rootNames(ui.document()) == Names{"B", "Camera", "First"});
    ui.drag(ui.centerOf("B", "Hierarchy"), ui.centerOf("First", "Hierarchy"));
    CHECK(rootNames(ui.document()) == Names{"Camera", "First"});
    CHECK(ui.find("B").parent() == &ui.find("First"));
    CHECK(ui.find("B").transform().worldPosition() == Vec2{2, 0});

    ui.fill("##search", "b", "Hierarchy");
    CHECK(ui.has("First", "Hierarchy"));
    CHECK(ui.has("B", "Hierarchy"));
    CHECK_FALSE(ui.has("Camera", "Hierarchy"));
}

TEST_CASE("shortcuts copy, paste, duplicate, and delete the selection") {
    UiDriver ui;
    ui.start(ui.makeProject());
    addSquare(ui, "A", {1, 0});
    ui.click("A", "Hierarchy");
    ui.key(ctrl | ImGuiKey_C);
    ui.key(ctrl | ImGuiKey_V);
    ui.key(ctrl | ImGuiKey_D);
    CHECK(rootNames(ui.document()) == Names{"Camera", "A", "A", "A"});
    ui.key(ImGuiKey_Delete);
    CHECK(rootNames(ui.document()) == Names{"Camera", "A", "A"});
    ui.key(ctrl | ImGuiKey_A);
    ui.key(ctrl | ImGuiKey_X);
    CHECK(rootNames(ui.document()).empty());
    ui.key(ctrl | ImGuiKey_Z);
    CHECK(rootNames(ui.document()) == Names{"Camera", "A", "A"});
    ui.key(ctrl | ImGuiMod_Shift | ImGuiKey_Z);
    CHECK(rootNames(ui.document()).empty());
}

TEST_CASE("menus inside the tree can change the tree") {
    UiDriver ui;
    ui.start(ui.makeProject());
    addSquare(ui, "A", {1, 0});
    ui.rightClick("A", "Hierarchy");
    ui.click("Create child");
    ui.click("Empty object");
    ui.key(ImGuiKey_Enter);
    REQUIRE(ui.find("A").children().size() == 1);
    CHECK(ui.find("A").children()[0]->transform().worldPosition() == Vec2{1, 0});
    ui.rightClick("A", "Hierarchy");
    ui.click("Delete");
    CHECK(rootNames(ui.document()) == Names{"Camera"});
}

TEST_CASE("the End key drops the selection to the ground, and the menu says what has none") {
    UiDriver ui;
    ui.start(ui.makeProject());
    const std::string_view components[] = {"BoxCollider"};
    REQUIRE(createObject(ui.document(), "Ground", {}, {}, components).ok());
    const auto crate = createObject(ui.document(), "Crate", {}, {0, 4}, components);
    REQUIRE(crate.ok());
    ui.session().selection.set({*crate});
    ui.key(ImGuiKey_End);
    ui.frames(2);
    CHECK(ui.find("Crate").transform().position().y == Approx(1.0f).margin(1e-4));
    ui.key(ctrl | ImGuiKey_Z);
    CHECK(ui.find("Crate").transform().position() == Vec2{0, 4});

    ui.session().selection.set({ui.find("Ground").fileId()});
    ui.click("Edit", "MainMenuBar");
    ui.click("Drop to ground");
    ui.frames(2);
    REQUIRE_FALSE(ui.editor().notices().list().empty());
    CHECK(ui.editor().notices().list().back().text == "There is no ground below \"Ground\".");
}

TEST_CASE("unsaved changes are saved, given up, or kept open before quitting") {
    UiDriver ui;
    ui.start(ui.makeProject());
    addSquare(ui, "A", {1, 0});
    ui.platform().push(newfoundland::QuitEvent{});
    ui.frames(3);
    CHECK_FALSE(ui.editor().isFinished());
    ui.click("Cancel", "Unsaved changes");
    CHECK_FALSE(ui.editor().isFinished());

    ui.platform().push(newfoundland::QuitEvent{});
    ui.frames(3);
    SECTION("saved") {
        ui.click("Save", "Unsaved changes");
        ui.frames(2);
        CHECK_FALSE(ui.document().isChanged());
    }
    SECTION("given up") {
        ui.click("Discard", "Unsaved changes");
        ui.frames(2);
        CHECK(ui.document().isChanged());
    }
    CHECK(ui.editor().isFinished());
}

TEST_CASE("a new scene gets its name when it is saved, and another one can be opened") {
    UiDriver ui;
    ui.start(ui.makeProject());
    ui.key(ctrl | ImGuiKey_N);
    ui.frames(2);
    CHECK(ui.document().path().empty());
    ui.key(ctrl | ImGuiKey_S);
    ui.frames(3);
    ui.fill("##path", "levels/two", "Save scene as");
    ui.click("Save", "Save scene as");
    ui.frames(2);
    CHECK(ui.document().path() == "res://levels/two.scene");

    ui.key(ctrl | ImGuiKey_O);
    ui.click("res://scenes/main.scene");
    ui.frames(2);
    CHECK(ui.document().path() == "res://scenes/main.scene");
    ui.key(ctrl | ImGuiKey_O);
    CHECK(ui.has("res://levels/two.scene"));
}

TEST_CASE("a scene that changes on disk is reloaded if the user wants it") {
    UiDriver ui;
    ui.start(ui.makeProject());
    const std::string file = ui.path("game/scenes/main.scene");
    std::string text = ui.platform().files().readText(file).value();
    text.replace(text.find("\"Camera\""), 8, "\"Observer\"");
    std::ofstream(file, std::ios::binary) << text;
    ui.frames(70);
    ui.click("Reload", "Scene changed on disk");
    ui.frames(2);
    CHECK(rootNames(ui.document()) == Names{"Observer"});
}

TEST_CASE("a project that another copy has open gives a warning") {
    UiDriver ui;
    const std::string project = ui.makeProject();
    const auto other = lockProject(ui.platform().files(), project);
    REQUIRE(other.ok());
    ui.start(project);
    CHECK_FALSE(ui.editor().session());
    ui.click("Open anyway", "Project in use");
    ui.frames(3);
    CHECK(ui.editor().session());
}

TEST_CASE("every component can be shown, and what it needs is added with it") {
    UiDriver ui;
    ui.start(ui.makeProject());
    std::vector<Id64> objects;
    for (const ComponentChoice& choice : componentChoices(ui.session().engine().registry())) {
        const std::string_view components[] = {choice.name};
        const auto id = createObject(ui.document(), choice.name, {}, {}, components);
        REQUIRE(id.ok());
        INFO(choice.name);
        ui.session().selection.set({*id});
        ui.frames(2);
        ui.reveal("Add component", "Inspector");
        objects.push_back(*id);
    }
    ui.session().selection.set(objects);
    ui.frames(2);
    ui.reveal("Add component", "Inspector");

    ui.session().createObject("Walker", {});
    ui.frames(2);
    ui.key(ImGuiKey_Enter);
    ui.click("Add component", "Inspector");
    ui.type("animator");
    ui.click("Animator", "List");
    ui.frames(2);
    REQUIRE_FALSE(ui.editor().notices().list().empty());
    CHECK(ui.editor().notices().list().back().text.find("Sprite Renderer") != std::string::npos);
}

TEST_CASE("the editor names the modules that it was built without") {
    UiDriver ui;
    const std::string project = ui.makeProject();
    std::string text = ui.platform().files().readText(project + "/project.mutt").value();
    text.insert(text.find('{') + 1, "\"modules\": [\"rocket\"],");
    std::ofstream(project + "/project.mutt", std::ios::binary) << text;
    ui.start(project);
    CHECK(ui.log().contains("rocket"));
    CHECK(ui.session().engine().missingModules() == Names{"rocket"});
}

TEST_CASE("a project removed from the recent list stays away after a restart") {
    UiDriver ui;
    ui.start(ui.makeProject());
    ui.stop();
    ui.start();
    REQUIRE(ui.has("##project"));

    ui.rightClick("##project");
    ui.click("Remove from this list");
    ui.frames(2);
    CHECK_FALSE(ui.has("##project"));
    ui.stop();
    ui.start();
    ui.frames(2);
    CHECK_FALSE(ui.has("##project"));
}

TEST_CASE("the interface uses Anta, and other fonts for characters that it lacks") {
    const UiDriver ui;
    ImFont& font = *ImGui::GetIO().Fonts->Fonts[0];
    REQUIRE(font.Sources.Size >= 2);
    CHECK(std::string_view(font.Sources[0]->Name) == "Anta");
    ImFontBaked& baked = *font.GetFontBaked(16.0f);
    REQUIRE(baked.FindGlyphNoFallback('A'));
    CHECK(baked.FindGlyphNoFallback('A')->SourceIdx == 0);
    REQUIRE(baked.FindGlyphNoFallback(0x2192));  // an arrow
    CHECK(baked.FindGlyphNoFallback(0x2192)->SourceIdx > 0);
}

TEST_CASE("the Inspector shows and changes what a script declares, also after the file changes") {
    UiDriver ui;
    const std::string project = ui.makeProject();
    const auto write = [&](const std::string& text) {
        REQUIRE(ui.platform().files().writeAtomic(project + "/player.lua", std::string_view(text)).ok());
    };
    write("return { properties = { { 'title', 'hero' } } }");
    ui.start(project);
    const Id64 hero = *createObject(ui.document(), "Hero", {}, {});
    ui.session().selection.set({hero});
    ui.frames(2);
    ui.click("Add component", "Inspector");
    ui.type("player");
    ui.click("res://player.lua", "List");
    ui.frames(2);

    ui.fill("##text", "champion", "Inspector");
    ui.key(ImGuiKey_Enter);
    CHECK(ui.document().text()->find("\"title\": \"champion\"") != std::string::npos);

    // Found after two checks, a second apart.
    write("return { properties = { { 'lives', 3 } } }");
    for (int i = 0; i < 3; ++i) {
        ui.platform().advance(1'000'000'000);
        ui.frames(1);
    }
    ui.frames(2);
    REQUIRE(ui.has("x", "Inspector"));
    CHECK(ui.document().text()->find("\"title\": \"champion\"") != std::string::npos);
    CHECK(ui.document().find(hero)->allComponents().back()->ownProperties()->properties.front().name == "lives");
    CHECK(ui.log().errorCount() == 0);
}

// --- Playing ---

namespace {

// Moves by 3 units per second, or by 60 while the action "go" is held.
constexpr const char* runner = R"(
local Runner = { properties = { { "speed", 3 } } }
function Runner:OnUpdate(dt)
    local speed = Input.isDown("go") and 60 or self.speed
    self.transform.position = self.transform.position + Vec2(speed * dt, 0)
end
return Runner
)";

Id64 startWithRunner(UiDriver& ui) {
    const std::string project = ui.makeProject();
    const auto& files = ui.platform().files();
    REQUIRE(files.writeAtomic(project + "/runner.lua", std::string_view(runner)).ok());
    REQUIRE(files.writeAtomic(project + "/project.mutt", std::string_view(R"({
        "format": "mutt.project", "version": 1, "name": "game",
        "sections": {"input": {"actions": {"go": {"type": "button", "bindings": ["key:G"]}}}}})")).ok());
    ui.start(project);
    const std::string_view components[] = {"Script"};
    const Id64 hero = *createObject(ui.document(), "Hero", {}, {}, components);
    CommandScope edit(ui.document(), "Choose script");
    edit.object(hero).set("Script.script", collie::AssetPointer(ui.document().world().assets().loadUntyped(
                                               {{}, "res://runner.lua"}, "Script", "a test")));
    REQUIRE(edit.commit().ok());
    ui.session().selection.set({hero});
    ui.frames(2);
    return hero;
}

float xOf(const SceneObjects& objects, Id64 id) { return objects.find(id)->transform().position().x; }

}  // namespace

TEST_CASE("a scene is played, paused, stepped, and stopped with the keyboard") {
    UiDriver ui;
    const Id64 hero = startWithRunner(ui);
    const std::string before = *ui.document().text();

    ui.key(ImGuiKey_F5);
    ui.frames(60);
    REQUIRE(ui.session().game());
    CHECK(xOf(*ui.session().game(), hero) > 2.0f);

    ui.key(ImGuiKey_F6);
    const float paused = xOf(*ui.session().game(), hero);
    ui.frames(30);
    CHECK(xOf(*ui.session().game(), hero) == paused);
    ui.key(ImGuiKey_F7);
    CHECK(xOf(*ui.session().game(), hero) == Catch::Approx(paused + 0.05f));
    ui.key(ImGuiKey_F6);
    ui.frames(10);
    // There is no jump by the time that the game was paused.
    CHECK(xOf(*ui.session().game(), hero) < paused + 1.0f);

    ui.key(shift | ImGuiKey_Escape);
    ui.frames(2);
    CHECK_FALSE(ui.session().game());
    CHECK(*ui.document().text() == before);
    CHECK(ui.session().selection.contains(hero));
    for (const auto& message : ui.log().messages()) {
        INFO(message.text);
        CHECK(message.severity != beagle::Severity::Error);
    }
}

TEST_CASE("every scene that the running game has loaded is a group in the Hierarchy") {
    UiDriver ui;
    startWithRunner(ui);
    REQUIRE(ui.document().saveAs("res://second.scene").ok());
    // New files are looked for once a second, and used when they no longer change.
    for (int i = 0; i < 3; ++i) {
        ui.platform().advance(1'000'000'000);
        ui.frames();
    }
    ui.key(ImGuiKey_F5);
    ui.frames(2);
    REQUIRE(ui.session().game());
    CHECK_FALSE(ui.has("second.scene###scene", "Hierarchy"));
    corgi::World& world = ui.session().game()->world();
    const auto request = world.requestAddedScene("res://second.scene");
    for (int i = 0; i < 200 && world.scenes().size() < 2; ++i) {
        ui.frames();
    }
    INFO(request->error().value_or("no error"));
    REQUIRE(world.scenes().size() == 2);
    corgi::GameObject* added = world.scenes()[1]->find("Hero");
    REQUIRE(added);
    added->setName("Added");
    ui.frames(2);
    CHECK(ui.has("Hero###object", "Hierarchy"));
    CHECK(ui.has("Added###object", "Hierarchy"));
    ui.clickLast("second.scene###scene", "Hierarchy");
    ui.frames(2);
    CHECK_FALSE(ui.has("Added###object", "Hierarchy"));
}

TEST_CASE("the game gets the keyboard only while its view has the focus") {
    UiDriver ui;
    const Id64 hero = startWithRunner(ui);
    ui.click("Play scene");
    ui.frames(3);
    const auto speedOf = [&] {
        const float start = xOf(*ui.session().game(), hero);
        ui.frames(60);
        return xOf(*ui.session().game(), hero) - start;
    };
    ui.platform().push(newfoundland::KeyEvent{newfoundland::Key::G, true});
    CHECK(speedOf() > 50.0f);

    ui.click("Hero###object", "Hierarchy");
    CHECK(speedOf() < 5.0f);

    ui.clickAt(ui.editor().gamePanel().shownArea().GetCenter());
    CHECK(speedOf() > 50.0f);
}

#if MUTT_DEV

TEST_CASE("a game hides the cursor only over its picture, and does not change the window of the editor") {
    UiDriver ui;
    startWithRunner(ui);
    ui.key(ImGuiKey_F5);
    ui.frames(3);
    auto* window = ui.session().game()->world().service<greyhound::WindowService>();
    REQUIRE(window);
    window->setCursor(greyhound::CursorMode::Hidden);
    const ImVec2 middle = ui.editor().gamePanel().shownArea().GetCenter();
    ui.clickAt(middle);
    ui.frames(2);
    CHECK(ImGui::GetMouseCursor() == ImGuiMouseCursor_None);
    CHECK(ui.platform().isCursorVisible());
    ui.moveTo(ui.centerOf("Hero###object", "Hierarchy"));
    ui.frames(2);
    CHECK(ImGui::GetMouseCursor() != ImGuiMouseCursor_None);
    ui.moveTo(middle);
    ui.key(ImGuiKey_F6);
    ui.frames(2);
    CHECK(ImGui::GetMouseCursor() != ImGuiMouseCursor_None);

    window->setFullscreen(true);
    CHECK_FALSE(window->isFullscreen());
    CHECK(ui.log().contains("cannot fill the screen while it runs in the editor"));
    const bool waits = window->vsync();
    window->setVsync(!waits);
    CHECK(window->vsync() == waits);
    CHECK(ui.log().contains("cannot change vertical sync while it runs in the editor"));
    REQUIRE(window->setMaxFps(30).ok());
    CHECK(window->maxFps() == 0);
    CHECK(ui.log().contains("cannot limit the frame rate while it runs in the editor"));
    ui.key(shift | ImGuiKey_Escape);
    ui.moveTo(middle);
    ui.frames(2);
    CHECK(ImGui::GetMouseCursor() != ImGuiMouseCursor_None);
}

TEST_CASE("the Stats panel shows the numbers of the running game") {
    UiDriver ui;
    startWithRunner(ui);
    ui.clickTab("Stats");
    CHECK_FALSE(ui.has("Frame time##greyhound/frame"));

    ui.key(ImGuiKey_F5);
    ui.clickTab("Stats");
    ui.frames(5);

    CHECK(ui.has("Frame time##greyhound/frame"));
    CHECK(ui.has("Draw calls##dalmatian/drawCalls"));
    ui.click("Draw calls##dalmatian/drawCalls");
    ui.moveTo(ui.centerOf("Graph"));
    ui.frames(2);
    CHECK(ui.has("Graph"));
}

#endif

TEST_CASE("while a game runs, the Inspector changes the game and not the scene") {
    UiDriver ui;
    const Id64 hero = startWithRunner(ui);
    const std::string before = *ui.document().text();
    ui.key(ImGuiKey_F5);
    ui.key(ImGuiKey_F6);
    CHECK_FALSE(ui.has("Add component", "Inspector"));

    ui.fill("##name", "Changed", "Inspector");
    ui.key(ImGuiKey_Enter);
    ui.click("Changed###object", "Hierarchy");
    ui.key(ImGuiKey_Delete);
    ui.frames(2);

    REQUIRE(ui.session().game()->find(hero));
    CHECK(ui.session().game()->find(hero)->name() == "Changed");
    CHECK(*ui.document().text() == before);
    ui.click("Stop");
    ui.frames(2);
    CHECK_FALSE(ui.session().game());
    CHECK(ui.document().find(hero)->name() == "Hero");
}

TEST_CASE("a script that is saved while the game runs takes effect and keeps the values of its properties") {
    UiDriver ui;
    const Id64 hero = startWithRunner(ui);
    ui.key(ImGuiKey_F5);
    ui.frames(5);
    const std::string stopped = "return { properties = { { 'speed', 3 }, { 'extra', true } } }";
    REQUIRE(ui.platform().files().writeAtomic(ui.path("game") + "/runner.lua", std::string_view(stopped)).ok());
    for (int i = 0; i < 3; ++i) {
        ui.platform().advance(1'000'000'000);
        ui.frames(1);
    }
    const float x = xOf(*ui.session().game(), hero);
    ui.frames(30);
    CHECK(xOf(*ui.session().game(), hero) == x);
    ui.key(shift | ImGuiKey_Escape);
    ui.frames(2);
    CHECK(ui.log().errorCount() == 0);
}

TEST_CASE("clicking a message in the Log selects the object that it names") {
    UiDriver ui;
    ui.start(ui.makeProject());
    const Id64 door = *createObject(ui.document(), "Door", {}, {});
    MUTT_LOG_WARN("script", "\"Door\" is locked");
    ui.frames(3);
    ui.clickTab("Log");
    ui.fill("##search", "locked", "Log");
    ui.frames(2);
    const ImRect list = ui.areaOf("##search", "Log");
    ui.clickAt({list.Min.x - 100.0f, list.Max.y + 20.0f});
    CHECK(ui.session().selection.contains(door));
}

TEST_CASE("the Scene view shows the running game, but does not move its objects") {
    UiDriver ui;
    const Id64 hero = startWithRunner(ui);
    ui.key(ImGuiKey_F5);
    ui.key(ImGuiKey_F6);
    ui.clickTab("Scene");
    ui.frames(3);
    REQUIRE(ui.has("View", "Scene"));
    REQUIRE_FALSE(ui.has("View", "Game"));

    const auto position = [&] { return ui.session().game()->find(hero)->transform().position(); };
    const Vec2 before = position();
    const ImVec2 at = ui.editor().scenePanel().toWindow(before);
    ui.session().selection.clear();
    ui.clickAt(at);
    CHECK(ui.session().selection.contains(hero));
    ui.drag(at, {at.x + 100, at.y});
    CHECK(position() == before);
    CHECK_FALSE(ui.session().drag);
}

TEST_CASE("the bounds of the selected camera are dragged in the Scene view") {
    UiDriver ui;
    ui.start(ui.makeProject());
    auto& camera = *ui.find("Camera").getComponent<dalmatian::Camera>();
    camera.setBounds({-6, -3, 12, 6});
    camera.transform().setPosition({1, -1});
    ui.session().selection.set({ui.find("Camera").fileId()});
    ui.frames(2);
    ui.drag(at(ui, {6, 1}), at(ui, {4, 1}));
    CHECK(camera.bounds().width == Approx(10).margin(0.1));
    CHECK(camera.bounds().x == -6);
    CHECK(camera.transform().position() == Vec2{1, -1});
    ui.key(ctrl | ImGuiKey_Z);
    CHECK(camera.bounds() == Rect{-6, -3, 12, 6});
}

TEST_CASE("the distance that a sound reaches is dragged in the Scene view") {
    UiDriver ui;
    ui.start(ui.makeProject());
    const std::vector<std::string_view> components{"AudioSource"};
    const Id64 stream = *createObject(ui.document(), "Stream", {}, {}, components);
    auto& source = *ui.find("Stream").getComponent<basset::AudioSource>();
    source.setPositional(true);
    REQUIRE(source.setMaxDistance(4).ok());
    ui.session().selection.set({stream});
    ui.frames(2);
    ui.drag(at(ui, {-4, 0}), at(ui, {-3, 0}));
    CHECK(source.maxDistance() == Approx(3).margin(0.1));
    ui.key(ctrl | ImGuiKey_Z);
    CHECK(source.maxDistance() == 4.0f);
    // Without its place, it has no distances to show.
    source.setPositional(false);
    ui.drag(at(ui, {-4, 0}), at(ui, {-3, 0}));
    CHECK(source.maxDistance() == 4.0f);
}

TEST_CASE("the four sides of a UI element are changed one by one, and none can be removed") {
    UiDriver ui;
    ui.start(ui.makeProject());
    const std::vector<std::string_view> components{"UIRect"};
    const Id64 panel = *createObject(ui.document(), "Panel", {}, {}, components);
    ui.session().selection.set({panel});
    ui.frames(2);
    CHECK_FALSE(ui.has("Add", "Inspector"));
    CHECK_FALSE(ui.has("=", "Inspector"));  // the handle for moving an item

    ui.fillNumber("##number", 2, "7", "Inspector");  // after the rotation and the left side

    std::string text = *ui.document().text();
    std::erase_if(text, [](char c) { return c == ' ' || c == '\n'; });
    CHECK(text.find("\"margins\":[0,7,0,0]") != std::string::npos);
}

TEST_CASE("unsaved work of a session that ended unexpectedly is offered and opened") {
    UiDriver ui;
    const std::string project = ui.makeProject();
    REQUIRE(savePreferences(ui.platform().files(), ui.path("user"), {.recoveryInterval = 1.0f}).ok());
    const std::string file = ui.path("game/scenes/main.scene");
    const std::string saved = ui.platform().files().readText(file).value();
    const std::string copies = ui.path("game/.mutt-cache/recovery/unsaved.json");
    ui.start(project);
    REQUIRE(createObject(ui.document(), "Late").ok());
    CHECK_FALSE(ui.platform().files().isFile(copies));
    ui.frames(70);
    CHECK(ui.platform().files().isFile(copies));
    ui.crash();

    ui.start(project);
    REQUIRE(ui.has("Open", "Recover unsaved work"));
    CHECK_FALSE(ui.document().scene().find("Late"));
    // Closing without an answer keeps the copies.
    ui.stop();
    CHECK(ui.platform().files().isFile(copies));
    ui.start(project);
    ui.click("Open", "Recover unsaved work");
    ui.frames(2);
    CHECK(ui.document().scene().find("Late"));
    CHECK(ui.document().isChanged());
    CHECK(ui.document().path() == "res://scenes/main.scene");
    CHECK(ui.platform().files().readText(file).value() == saved);

    ui.key(ImGuiMod_Ctrl | ImGuiKey_S);
    ui.frames(4);
    CHECK_FALSE(ui.document().isChanged());
    CHECK_FALSE(ui.platform().files().isFile(copies));
}

TEST_CASE("nothing is offered after a normal end, or after the copies were discarded") {
    UiDriver ui;
    const std::string project = ui.makeProject();
    REQUIRE(savePreferences(ui.platform().files(), ui.path("user"), {.recoveryInterval = 1.0f}).ok());
    ui.start(project);
    REQUIRE(createObject(ui.document(), "Late").ok());
    ui.frames(70);
    ui.stop();
    ui.start(project);
    CHECK_FALSE(ui.has("Open", "Recover unsaved work"));

    REQUIRE(createObject(ui.document(), "Late").ok());
    ui.crash();
    ui.start(project);
    ui.click("Discard", "Recover unsaved work");
    ui.frames(2);
    CHECK(ui.editor().notices().list().empty());
    CHECK_FALSE(ui.document().isChanged());
    ui.crash();
    ui.start(project);
    CHECK_FALSE(ui.has("Open", "Recover unsaved work"));
}

TEST_CASE("the particles of a selected emitter move without a running game") {
    UiDriver ui;
    ui.start(ui.makeProject());
    const std::string_view components[] = {"ParticleEmitter"};
    const auto created = createObject(ui.document(), "Fire", {}, {}, components);
    REQUIRE(created.ok());
    ui.session().selection.set({});
    ui.frames(30);
    const auto& emitter = *ui.document().find(*created)->getComponent<dalmatian::ParticleEmitter>();
    CHECK(emitter.particleCount() == 0);
    CHECK_FALSE(ui.has("Restart particles", "Scene"));

    ui.session().selection.set({*created});
    ui.frames(30);
    CHECK(emitter.particleCount() >= 4);
    ui.click("Stop particles", "Scene");
    ui.frames(10);
    CHECK(emitter.particleCount() == 0);
    ui.click("Restart particles", "Scene");
    ui.frames(30);
    CHECK(emitter.particleCount() >= 4);
    // This is no change of the scene.
    CHECK(ui.document().history().commandCount() == 1);

    ui.session().selection.set({});
    ui.frames(3);
    CHECK_FALSE(emitter.isAlive());
}

TEST_CASE("the lowest and the highest value of a particle are changed in the Inspector") {
    UiDriver ui;
    ui.start(ui.makeProject());
    const std::string_view components[] = {"ParticleEmitter"};
    const auto created = createObject(ui.document(), "Fire", {}, {}, components);
    REQUIRE(created.ok());
    ui.session().selection.set({*created});
    ui.frames(3);
    ui.reveal("##Max", "Inspector");
    ui.fillNumber("##Min", 0, "0.5", "Inspector");
    ui.fillNumber("##Max", 0, "3", "Inspector");
    ui.frames(3);
    CHECK(ui.document().find(*created)->getComponent<dalmatian::ParticleEmitter>()->lifetime() == Vec2{0.5f, 3});
    CHECK(ui.log().errorCount() == 0);
}
