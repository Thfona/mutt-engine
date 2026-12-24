#include "mutt/shepherd/canvas_tools.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include "headless_editor.h"
#include "mutt/shepherd/object_commands.h"

using namespace mutt;
using namespace mutt::shepherd;
using namespace mutt::shepherd::test;
using namespace mutt::papillon;
using Catch::Approx;

namespace {

constexpr HandleSize handles{.length = 60.0f, .square = 6.0f, .tolerance = 4.0f};

struct CanvasEditor : HeadlessEditor {
    CanvasEditor() { canvas = add("Canvas", {}, {"Canvas"}); }

    Id64 add(const char* name, Id64 parent, std::vector<std::string_view> components) {
        const auto created = createObject(document, name, parent, {}, components);
        REQUIRE(created.ok());
        return *created;
    }
    // An element with a size of 100 by 100.
    Id64 element(const char* name, Id64 parent, HorizontalAnchor horizontal = HorizontalAnchor::Center,
                 VerticalAnchor vertical = VerticalAnchor::Center, Vec2 offset = {}) {
        const Id64 id = add(name, parent, {"UIImage"});
        CommandScope edit(document, "Prepare");
        edit.object(id)
            .set("UIRect.horizontal", collie::TypeTraits<HorizontalAnchor>::toVar(document.world().registry(), horizontal))
            .set("UIRect.vertical", collie::TypeTraits<VerticalAnchor>::toVar(document.world().registry(), vertical))
            .set("UIRect.offset", offset);
        REQUIRE(edit.commit().ok());
        return id;
    }
    UIRect& rect(Id64 id) { return *document.find(id)->getComponent<UIRect>(); }
    // In a window of 1280 by 720 pixels, where a unit is a pixel.
    CanvasPreview preview() { return previewCanvas(document, canvas, {"", GameSize::Kind::Resolution, {1280, 720}}).value(); }
    Rect box(Id64 id) {
        const CanvasPreview shown = preview();
        const auto* found = elementOf(document, shown, id);
        REQUIRE(found);
        return found->matrix.transformBounds(found->box());
    }
    void drag(TransformTool tool, TransformHandle handle, Vec2 from, Vec2 to, SnapSettings snap = {}) {
        const auto drag = CanvasDrag::withTool(document, preview(), selection, tool, handle, from);
        drag->update(to, snap);
        REQUIRE(drag->commit().ok());
    }
    void dragSide(AreaHandle side, Vec2 distance, SnapSettings snap = {}) {
        const auto drag = CanvasDrag::withSide(document, preview(), selection, side, {});
        drag->update(distance, snap);
        REQUIRE(drag->commit().ok());
    }
    void check(const Rect& actual, const Rect& expected) {
        CHECK(actual.x == Approx(expected.x).margin(0.01));
        CHECK(actual.y == Approx(expected.y).margin(0.01));
        CHECK(actual.width == Approx(expected.width).margin(0.01));
        CHECK(actual.height == Approx(expected.height).margin(0.01));
    }

    Id64 canvas;
    Selection selection;
};

}  // namespace

TEST_CASE("the canvas of an element is found, and other objects have none") {
    CanvasEditor editor;
    const Id64 panel = editor.element("Panel", editor.canvas);
    editor.selection.set({editor.element("Label", panel)});
    REQUIRE(canvasOf(editor.document, editor.selection));
    CHECK(canvasOf(editor.document, editor.selection)->fileId() == editor.canvas);
    editor.selection.set({editor.create("Player")});
    CHECK_FALSE(canvasOf(editor.document, editor.selection));
}

TEST_CASE("elements are picked from front to back, and the canvas itself is not") {
    CanvasEditor editor;
    const Id64 panel = editor.element("Panel", editor.canvas);
    const Id64 label = editor.element("Label", panel);
    const Id64 far = editor.element("Far", editor.canvas, HorizontalAnchor::Left);
    const CanvasPreview shown = editor.preview();
    CHECK(elementsAt(editor.document, shown, {40, 40}) == std::vector{label, panel});
    CHECK(elementsAt(editor.document, shown, {300, 300}).empty());
    CHECK(elementsIn(editor.document, shown, {-700, -10, 100, 20}) == std::vector{far});
}

TEST_CASE("moving an element changes its offset from the edge that it is anchored to") {
    CanvasEditor editor;
    const Id64 id = editor.element("Corner", editor.canvas, HorizontalAnchor::Right, VerticalAnchor::Top, {20, 10});
    editor.selection.set({id});
    const Rect before = editor.box(id);

    editor.drag(TransformTool::Move, TransformHandle::Both, {0, 0}, {-30.2f, -7.4f});

    CHECK(editor.rect(id).offset() == Vec2{50, 17});
    editor.check(editor.box(id), {before.x - 30, before.y - 7, 100, 100});
    CHECK(editor.document.history().nextUndo()->name == "Move Corner");
    REQUIRE(editor.document.undo().ok());
    CHECK(editor.rect(id).offset() == Vec2{20, 10});

    // The arrows keep the other direction.
    editor.drag(TransformTool::Move, TransformHandle::X, {0, 0}, {-30, -7});
    CHECK(editor.rect(id).offset() == Vec2{50, 10});
}

TEST_CASE("a snapped element lands on the grid, and others keep their distance to it") {
    CanvasEditor editor;
    const Id64 first = editor.element("First", editor.canvas, HorizontalAnchor::Left, VerticalAnchor::Bottom, {3, 4});
    const Id64 second = editor.element("Second", editor.canvas, HorizontalAnchor::Right, VerticalAnchor::Top, {7, 7});
    editor.selection.set({second, first});
    SnapSettings snap;
    snap.enabled = true;

    editor.drag(TransformTool::Move, TransformHandle::Both, {0, 0}, {18, 11}, snap);

    CHECK(editor.rect(first).offset() == Vec2{20, 20});  // 21 and 15
    CHECK(editor.rect(second).offset() == Vec2{7 - 17, 7 - 16});
}

TEST_CASE("moving an element that stretches changes its margins") {
    CanvasEditor editor;
    const Id64 id = editor.element("Bar", editor.canvas, HorizontalAnchor::Stretch, VerticalAnchor::Bottom);
    editor.selection.set({id});
    editor.drag(TransformTool::Move, TransformHandle::Both, {0, 0}, {15, 5});
    CHECK(editor.rect(id).margins() == Sides{15, 0, -15, 0});
    CHECK(editor.rect(id).offset() == Vec2{0, 5});
}

TEST_CASE("dragging a side resizes an element, and the opposite side stays") {
    CanvasEditor editor;
    const auto horizontal = GENERATE(HorizontalAnchor::Left, HorizontalAnchor::Center, HorizontalAnchor::Right,
                                     HorizontalAnchor::Stretch);
    const auto vertical = GENERATE(VerticalAnchor::Top, VerticalAnchor::Center, VerticalAnchor::Bottom,
                                   VerticalAnchor::Stretch);
    const Id64 id = editor.element("Panel", editor.canvas, horizontal, vertical, {10, 10});
    editor.selection.set({id});
    const Rect before = editor.box(id);
    editor.dragSide({1, -1}, {30, -20});
    editor.check(editor.box(id), {before.x, before.y - 20, before.width + 30, before.height + 20});
    editor.dragSide({-1, 0}, {12, 99});
    editor.check(editor.box(id), {before.x + 12, before.y - 20, before.width + 18, before.height + 20});
}

TEST_CASE("an element that is turned is resized along its own sides") {
    CanvasEditor editor;
    const Id64 id = editor.element("Turned", editor.canvas);
    CommandScope turn(editor.document, "Turn");
    turn.object(id).set("transform.rotation", 90.0);
    REQUIRE(turn.commit().ok());
    editor.selection.set({id});
    // Its right side is up.
    editor.dragSide({1, 0}, {0, 40});
    CHECK(editor.rect(id).size() == Vec2{140, 100});
    editor.check(editor.box(id), {-50, -50, 100, 140});
}

TEST_CASE("elements in a stack can be resized but not moved") {
    CanvasEditor editor;
    const Id64 stack = editor.add("Stack", editor.canvas, {"UIStack"});
    const Id64 id = editor.element("Item", stack);
    editor.selection.set({id});
    CHECK_FALSE(canvasFrame(editor.document, editor.preview(), editor.selection, TransformTool::Move));
    CHECK(canvasFrame(editor.document, editor.preview(), editor.selection, TransformTool::Scale));
    CHECK(anchorLines(editor.document, editor.preview(), id).empty());
    editor.dragSide({0, 1}, {0, 25});
    CHECK(editor.rect(id).size() == Vec2{100, 125});
    CHECK(editor.rect(id).offset() == Vec2{});
}

TEST_CASE("the canvas has no handles, because it always covers the screen") {
    CanvasEditor editor;
    editor.selection.set({editor.canvas});
    CHECK_FALSE(canvasFrame(editor.document, editor.preview(), editor.selection, TransformTool::Move));
    CHECK_FALSE(canvasFrame(editor.document, editor.preview(), editor.selection, TransformTool::Scale));
}

TEST_CASE("turning an element snaps its rotation") {
    CanvasEditor editor;
    const Id64 id = editor.element("Sign", editor.canvas);
    editor.selection.set({id});
    SnapSettings snap;
    snap.enabled = true;
    editor.drag(TransformTool::Rotate, TransformHandle::Ring, {60, 0}, {42, 41}, snap);
    CHECK(editor.document.find(id)->transform().rotation() == Approx(45.0f));
}

TEST_CASE("the sides of an element can be grabbed at any zoom, and its middle cannot") {
    CanvasEditor editor;
    const Id64 id = editor.element("Panel", editor.canvas);
    const CanvasPreview shown = editor.preview();
    const auto& element = *elementOf(editor.document, shown, id);
    CHECK(sideAt(element, handles, {51, 0}) == AreaHandle{1, 0});
    CHECK(sideAt(element, handles, {-49, -52}) == AreaHandle{-1, -1});
    CHECK_FALSE(sideAt(element, handles, {0, 0}));
    CHECK_FALSE(sideAt(element, handles, {60, 0}));
}

TEST_CASE("lines lead from an element to its anchors") {
    CanvasEditor editor;
    const Id64 id = editor.element("Corner", editor.canvas, HorizontalAnchor::Right, VerticalAnchor::Top, {20, 10});
    const auto lines = anchorLines(editor.document, editor.preview(), id);
    REQUIRE(lines.size() == 2);
    CHECK(lines[0].from == Vec2{620, 300});
    CHECK(lines[0].to == Vec2{640, 300});
    CHECK(lines[1].from == Vec2{570, 350});
    CHECK(lines[1].to == Vec2{570, 360});
    editor.element("Wide", editor.canvas, HorizontalAnchor::Stretch, VerticalAnchor::Stretch);
    CHECK(anchorLines(editor.document, editor.preview(), editor.id("Wide")).size() == 4);
}

TEST_CASE("an element stays where it is when it gets other anchors") {
    CanvasEditor editor;
    const Id64 id = editor.element("Panel", editor.canvas, HorizontalAnchor::Center, VerticalAnchor::Center, {30, -40});
    const Rect before = editor.box(id);
    const std::vector objects{id};
    REQUIRE(setAnchors(editor.document, editor.preview(), objects, HorizontalAnchor::Stretch, VerticalAnchor::Bottom).ok());
    CHECK(editor.rect(id).horizontal() == HorizontalAnchor::Stretch);
    CHECK(editor.rect(id).vertical() == VerticalAnchor::Bottom);
    editor.check(editor.box(id), before);
    REQUIRE(editor.document.undo().ok());
    CHECK(editor.rect(id).offset() == Vec2{30, -40});
}
