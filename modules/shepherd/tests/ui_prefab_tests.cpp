#include <catch2/catch_test_macros.hpp>

#include "mutt/dalmatian/sprite_renderer.h"
#include "mutt/shepherd/object_commands.h"
#include "mutt/shepherd/prefab_commands.h"
#include "ui_driver.h"

using namespace mutt;
using namespace mutt::shepherd;
using namespace mutt::shepherd::test;

namespace {

constexpr const char* unsavedTitle = "Unsaved changes";

struct PrefabUi : UiDriver {
    PrefabUi() { start(makeProject()); }

    void create(const char* name, std::vector<std::string_view> components = {}) {
        REQUIRE(createObject(document(), name, {}, {}, components).ok());
        frames(2);
    }
    // An instance of res://Tank.prefab with a sprite and a turret.
    void makeTank() {
        create("Tank", {"SpriteRenderer"});
        REQUIRE(createObject(document(), "Turret", find("Tank").fileId()).ok());
        frames(2);
        drag(centerOf("Tank", "Hierarchy"), centerOf("Project", "Assets"));
        frames(3);
        REQUIRE(find("Tank").prefab());
    }
    // The order is the last number of the sprite. Its name is to the left of the field.
    void openMenuOfOrder() {
        const ImGuiWindow* window = ImGui::FindWindowByName("Inspector");
        REQUIRE(window);
        for (int i = 0; i < 10; ++i) {
            moveTo({window->Pos.x + 4.0f, window->Pos.y + window->Size.y * 0.5f});
            wheel(-5);
        }
        const float y = lastCenterOf("##number", "Inspector").y;
        moveTo({window->Pos.x + ImGui::GetFontSize() * 1.6f, y});
        button(1, true);
        button(1, false);
    }
    int order(const corgi::GameObject& object) { return object.getComponent<dalmatian::SpriteRenderer>()->order(); }
};

}  // namespace

TEST_CASE("an object that is dragged to the Assets panel becomes an instance of a new prefab") {
    PrefabUi ui;
    ui.makeTank();
    CHECK(ui.platform().files().isFile(ui.path("game/Tank.prefab")));
    CHECK(ui.has("Tank.prefab", "Files"));

    // The prefab goes back into the scene.
    ui.drag(ui.centerOf("Tank.prefab", "Files"), ui.editor().scenePanel().toWindow({2, 1}));
    ui.frames(3);
    CHECK(ui.document().scene().findAll("Tank").size() == 2);
    ui.drag(ui.centerOf("Tank.prefab", "Files"), ui.centerOf("Rest", "Hierarchy"));
    ui.frames(3);
    CHECK(ui.document().scene().findAll("Tank").size() == 3);
}

TEST_CASE("the Inspector reverts a value of an instance, and applies it to the prefab") {
    PrefabUi ui;
    ui.makeTank();
    const Id64 first = ui.find("Tank").fileId();
    const std::vector<std::string> prefab{"res://Tank.prefab"};
    const auto placed = placeAssets(ui.document(), prefab, {3, 0});
    REQUIRE(placed.ok());
    ui.session().selection.set({first});
    ui.frames(2);
    ui.fillNumber("##number", 0, "0", "Inspector");  // a position is no difference
    CHECK(ui.session().differences(first).empty());

    const auto change = [&](int value) {
        CommandScope edit(ui.document(), "Change Order");
        edit.object(first).set("SpriteRenderer.order", value);
        REQUIRE(edit.commit().ok());
        ui.frames(2);
    };
    change(4);
    REQUIRE(ui.session().differences(first).size() == 1);
    ui.openMenuOfOrder();
    ui.click("Revert");
    ui.frames(3);
    CHECK(ui.order(*ui.document().find(first)) == 0);

    change(5);
    ui.openMenuOfOrder();
    ui.click("Apply to prefab");
    ui.frames(3);
    CHECK(ui.order(*ui.document().find(placed->front())) == 5);
    CHECK(ui.session().differences(first).empty());
}

TEST_CASE("what was removed from an instance comes back from the Inspector") {
    PrefabUi ui;
    ui.makeTank();
    ui.session().selection.set({ui.find("Turret").fileId()});  // unfolds its parent
    ui.frames(3);
    ui.click("Turret", "Hierarchy");
    ui.key(ImGuiKey_Delete);
    ui.frames(2);
    ui.click("Tank", "Hierarchy");
    ui.frames(2);
    CHECK_FALSE(ui.document().scene().find("Turret"));
    ui.rightClick("Removed Turret", "Inspector");
    ui.click("Revert");
    ui.frames(3);
    CHECK(ui.document().scene().find("Turret"));
}

TEST_CASE("the menu of the Hierarchy unlinks an instance") {
    PrefabUi ui;
    ui.makeTank();
    ui.rightClick("Tank", "Hierarchy");
    ui.click("Unlink prefab");
    ui.frames(3);
    CHECK_FALSE(ui.find("Tank").prefab());
}

TEST_CASE("a prefab is opened, changed, saved, and left, and its instances follow") {
    PrefabUi ui;
    ui.makeTank();
    REQUIRE(ui.document().saveAs("res://main.scene").ok());
    ui.session().state.viewPosition = {7, 8};
    ui.doubleClick("Tank.prefab", "Files");
    ui.frames(4);
    REQUIRE(ui.document().isPrefab());
    CHECK(ui.session().selection.ids().front() == ui.find("Tank").fileId());

    CommandScope edit(ui.document(), "Change Order");
    edit.object(ui.find("Tank").fileId()).set("SpriteRenderer.order", 3);
    REQUIRE(edit.commit().ok());
    ui.click("Back to scene");
    ui.frames(2);
    REQUIRE(ui.has("Save", unsavedTitle));
    ui.click("Cancel", unsavedTitle);
    ui.frames(2);
    CHECK(ui.document().isPrefab());
    ui.click("Back to scene");
    ui.frames(2);
    ui.click("Save", unsavedTitle);
    ui.frames(4);
    CHECK_FALSE(ui.document().isPrefab());
    CHECK(ui.order(ui.find("Tank")) == 3);
    CHECK(ui.session().state.viewPosition == Vec2{7, 8});

    // Undo goes to the prefab again, and discarding it forgets the command.
    ui.key(ImGuiMod_Ctrl | ImGuiKey_Z);
    ui.frames(3);
    REQUIRE(ui.document().isPrefab());
    CHECK(ui.order(ui.find("Tank")) == 0);
    ui.click("Back to scene");
    ui.frames(2);
    ui.click("Discard", unsavedTitle);
    ui.frames(4);
    CHECK_FALSE(ui.document().isPrefab());
    CHECK(ui.order(ui.find("Tank")) == 3);
    CHECK_FALSE(ui.document().isChanged());
}

TEST_CASE("the scene that belongs to an open prefab is saved before another one is opened") {
    PrefabUi ui;
    ui.makeTank();
    REQUIRE(ui.document().saveAs("res://main.scene").ok());
    ui.create("Late");
    ui.doubleClick("Tank.prefab", "Files");
    ui.frames(4);
    REQUIRE(ui.document().isPrefab());
    ui.key(ImGuiMod_Ctrl | ImGuiKey_N);
    ui.frames(2);
    REQUIRE(ui.has("Save", unsavedTitle));
    ui.click("Save", unsavedTitle);
    ui.frames(5);
    CHECK_FALSE(ui.document().isPrefab());
    CHECK(ui.document().path().empty());
    const auto saved = ui.platform().files().readText(ui.path("game/main.scene"));
    REQUIRE(saved.ok());
    CHECK(saved->find("Late") != std::string::npos);
}

TEST_CASE("the editor remembers the scene and not the prefab that is open") {
    PrefabUi ui;
    ui.makeTank();
    REQUIRE(ui.document().saveAs("res://main.scene").ok());
    ui.doubleClick("Tank.prefab", "Files");
    ui.frames(4);
    ui.stop();
    ui.start(ui.path("game"));
    ui.frames(3);
    CHECK(ui.document().path() == "res://main.scene");
}

TEST_CASE("the Inspector offers the prefab of every level, and shows what an outer one changed") {
    PrefabUi ui;
    ui.create("Squad");
    ui.create("Tank", {"SpriteRenderer"});
    const Id64 tank = ui.find("Tank").fileId();
    const Id64 squad = ui.find("Squad").fileId();
    REQUIRE(createPrefab(ui.document(), tank, "res://").ok());
    REQUIRE(moveObjects(ui.document(), std::vector{tank}, squad).ok());
    REQUIRE(createPrefab(ui.document(), squad, "res://").ok());
    CommandScope edit(ui.document(), "Change Order");
    edit.object(tank).set("SpriteRenderer.order", 4);
    REQUIRE(edit.commit().ok());
    ui.session().selection.set({tank});
    ui.frames(3);
    // The component gets a new ID when the instances are made again.
    const auto changedIn = [&] {
        const auto* sprite = ui.document().find(tank)->getComponent<dalmatian::SpriteRenderer>();
        return ui.session().changedIn(squad, tank, sprite->fileId(), "order");
    };
    CHECK(changedIn().empty());

    ui.openMenuOfOrder();
    ui.click("Apply to prefab");
    ui.frames(2);
    CHECK(ui.has("Tank.prefab", ""));
    ui.click("Squad.prefab", "");
    ui.frames(3);

    CHECK(ui.session().differences(squad).empty());
    CHECK(changedIn() == "res://Squad.prefab");
    CHECK(ui.order(*ui.document().find(tank)) == 4);
}
