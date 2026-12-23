#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "mutt/papillon/elements.h"
#include "mutt/papillon/layout.h"
#include "mutt/shepherd/object_commands.h"
#include "ui_driver.h"

using namespace mutt;
using namespace mutt::shepherd;
using namespace mutt::shepherd::test;
using namespace mutt::papillon;
using Catch::Approx;

namespace {

struct CanvasUi : UiDriver {
    CanvasUi() {
        start(makeProject());
        canvas = create("Canvas", {}, "Canvas");
        panel = create("Panel", canvas, "UIImage");
        player = create("Player", {}, "SpriteRenderer");
        select(panel);
    }
    Id64 create(const char* name, Id64 parent, std::string_view component) {
        const std::string_view components[] = {component};
        const auto created = createObject(document(), name, parent, {}, components);
        REQUIRE(created.ok());
        return *created;
    }
    void select(Id64 id) {
        session().selection.set({id});
        frames(3);
    }
    std::vector<Id64> selected() { return {session().selection.ids().begin(), session().selection.ids().end()}; }
    ui::ScenePanel& scene() { return editor().scenePanel(); }
    ImVec2 at(Vec2 place) { return scene().toWindow(place); }
    UIRect& rect() { return *document().find(panel)->getComponent<UIRect>(); }

    Id64 canvas;
    Id64 panel;
    Id64 player;
};

}  // namespace

TEST_CASE("selecting an element shows its canvas, and selecting something else shows the world again") {
    CanvasUi ui;
    REQUIRE(ui.scene().canvas());
    CHECK(ui.scene().canvas()->size == Vec2{1280, 720});
    const float worldHeight = ui.session().state.viewHeight;

    ui.select(ui.player);
    CHECK_FALSE(ui.scene().canvas());
    CHECK(ui.session().state.viewHeight == worldHeight);

    ui.select(ui.canvas);
    REQUIRE(ui.scene().canvas());
    ui.click("Back to world", "Scene");
    ui.frames(2);
    CHECK_FALSE(ui.scene().canvas());
    CHECK(ui.session().selection.empty());
}

TEST_CASE("clicking on a canvas selects elements, and an empty place selects the canvas itself") {
    CanvasUi ui;
    ui.clickAt(ui.at({300, 200}));
    ui.frames(2);
    CHECK(ui.selected() == std::vector<Id64>{ui.canvas});
    REQUIRE(ui.scene().canvas());
    ui.clickAt(ui.at({20, 20}));
    ui.frames(2);
    CHECK(ui.selected() == std::vector<Id64>{ui.panel});
}

TEST_CASE("dragging the handles of an element moves and resizes it, with undo") {
    CanvasUi ui;
    ui.session().tool = TransformTool::Move;
    ui.frames(2);
    ui.drag(ui.at({0, 0}), ui.at({120, -60}));
    ui.frames(2);
    // A point in the window covers more than one unit.
    CHECK(ui.rect().offset().x == Approx(120).margin(3));
    CHECK(ui.rect().offset().y == Approx(-60).margin(3));
    CHECK(ui.rect().offset().x == std::round(ui.rect().offset().x));
    ui.key(ImGuiMod_Ctrl | ImGuiKey_Z);
    CHECK(ui.rect().offset() == Vec2{});

    ui.session().tool = TransformTool::Scale;
    ui.frames(2);
    ui.drag(ui.at({50, 50}), ui.at({150, 90}));
    ui.frames(2);
    CHECK(ui.rect().size().x == Approx(200).margin(3));
    CHECK(ui.rect().size().y == Approx(140).margin(3));
    ui.key(ImGuiMod_Ctrl | ImGuiKey_Z);
    CHECK(ui.rect().size() == Vec2{100, 100});
}

TEST_CASE("the anchor buttons set both directions at once, and the element stays in its place") {
    CanvasUi ui;
    ui.click("Anchors", "Scene");
    ui.frames(2);
    ui.click("##bottom right");
    ui.frames(2);
    CHECK(ui.rect().horizontal() == HorizontalAnchor::Right);
    CHECK(ui.rect().vertical() == VerticalAnchor::Bottom);
    CHECK(ui.rect().offset() == Vec2{590, 310});
}

TEST_CASE("the layout can be tested in other window shapes") {
    CanvasUi ui;
    ui.click("##shape", "Scene");
    ui.frames(2);
    ui.click("4:3");
    ui.frames(2);
    REQUIRE(ui.scene().canvas());
    CHECK(ui.scene().canvas()->size.x == Approx(1280));
    CHECK(ui.scene().canvas()->size.y == Approx(960));
}
