#include <catch2/catch_approx.hpp>
#include <cmath>

#include "headless_editor.h"
#include "mutt/basset/audio_source.h"
#include "mutt/dalmatian/lights.h"
#include "mutt/shepherd/object_commands.h"
#include "mutt/shepherd/transform_tool.h"

using namespace mutt;
using namespace mutt::shepherd;
using namespace mutt::shepherd::test;
using Catch::Approx;

namespace {

constexpr SnapSettings noSnap{};
constexpr SnapSettings snap{.enabled = true};

struct Tool {
    HeadlessEditor editor;
    Selection selection;

    Id64 add(const std::string& name, Vec2 position, Id64 parent = {}) {
        const auto id = createObject(editor.document, name, parent, position);
        REQUIRE(id.ok());
        selection.add(*id);
        return *id;
    }
    void drag(TransformTool tool, TransformHandle handle, Vec2 from, Vec2 to, SnapSettings settings = noSnap,
              HandleAxes axes = HandleAxes::World) {
        TransformDrag drag(editor.document, selection, tool, handle, axes, HandleSize{}, from);
        drag.update(lerp(from, to, 0.37f), settings);  // on the way
        drag.update(to, settings);
        const auto result = drag.commit();
        REQUIRE(result.ok());
    }
    const corgi::Transform& transform(const std::string& name) { return editor.find(name).transform(); }
};

void checkNear(Vec2 actual, Vec2 expected) {
    CHECK(actual.x == Approx(expected.x).margin(1e-4));
    CHECK(actual.y == Approx(expected.y).margin(1e-4));
}

}  // namespace

TEST_CASE("moving follows the pointer, or one axis only") {
    Tool tool;
    tool.add("A", {1, 1});
    tool.drag(TransformTool::Move, TransformHandle::Both, {1, 1}, {3, 5});
    checkNear(tool.transform("A").position(), {3, 5});
    tool.drag(TransformTool::Move, TransformHandle::X, {3, 5}, {4, 9});
    checkNear(tool.transform("A").position(), {4, 5});
    tool.drag(TransformTool::Move, TransformHandle::Y, {4, 5}, {9, 6});
    checkNear(tool.transform("A").position(), {4, 6});
}

TEST_CASE("one drag is one undo step, and cancelling leaves no trace") {
    Tool tool;
    tool.add("A", {1, 1});
    const std::string before = tool.editor.text();
    const std::size_t commands = tool.editor.document.history().commandCount();
    {
        TransformDrag drag(tool.editor.document, tool.selection, TransformTool::Move, TransformHandle::Both,
                           HandleAxes::World, {}, {1, 1});
        drag.update({7, 7}, noSnap);
        drag.cancel();
    }
    CHECK(tool.editor.text() == before);
    tool.drag(TransformTool::Move, TransformHandle::Both, {1, 1}, {2, 2});
    CHECK(tool.editor.document.history().commandCount() == commands + 1);
    CHECK(tool.editor.document.history().nextUndo()->name == "Move A");
    REQUIRE(tool.editor.document.undo().ok());
    CHECK(tool.editor.text() == before);
}

TEST_CASE("snapped objects land exactly on the grid and others keep their distance") {
    Tool tool;
    tool.add("Other", {0.3f, 0.3f});
    tool.add("Last", {1.13f, 2.21f});  // the most recently selected one snaps
    SnapSettings fine = snap;
    fine.grid = 0.1f;
    tool.drag(TransformTool::Move, TransformHandle::Both, {0, 0}, {3.333f, -0.777f}, fine);
    CHECK(tool.transform("Last").position() == Vec2{45 * 0.1f, 14 * 0.1f});
    checkNear(tool.transform("Other").position(), Vec2{0.3f - 1.13f, 0.3f - 2.21f} + Vec2{4.5f, 1.4f});

    // Along one axis, the other coordinate stays as it is.
    tool.selection.clear();
    tool.add("Alone", {0.2f, 0.2f});
    tool.drag(TransformTool::Move, TransformHandle::X, {0, 0}, {1.0f, 0}, snap);
    CHECK(tool.transform("Alone").position() == Vec2{1.0f, 0.2f});
}

TEST_CASE("a selected child of a selected parent does not move twice") {
    Tool tool;
    const Id64 parent = tool.add("Parent", {0, 0});
    tool.add("Child", {1, 0}, parent);
    tool.drag(TransformTool::Move, TransformHandle::Both, {0, 0}, {2, 2});
    CHECK(tool.transform("Child").position() == Vec2{1, 0});
    checkNear(tool.transform("Child").worldPosition(), {3, 2});
}

TEST_CASE("a child inside a turned and scaled parent follows the pointer") {
    Tool tool;
    const Id64 parent = tool.add("Parent", {5, 5});
    tool.selection.clear();
    tool.add("Child", {6, 5}, parent);
    {
        CommandScope edit(tool.editor.document, "Turn");
        edit.object(parent).set("transform.rotation", 90.0).set("transform.scale", Vec2{2, 2});
        REQUIRE(edit.commit().ok());
    }
    const Vec2 start = tool.transform("Child").worldPosition();
    tool.drag(TransformTool::Move, TransformHandle::Both, start, start + Vec2{1, -3});
    checkNear(tool.transform("Child").worldPosition(), start + Vec2{1, -3});
    tool.drag(TransformTool::Move, TransformHandle::Both, start, start + Vec2{0.1f, 0.1f}, snap);
    const Vec2 snapped = tool.transform("Child").worldPosition() * 2.0f;
    checkNear(snapped, {std::round(snapped.x), std::round(snapped.y)});
}

TEST_CASE("handles can follow the axes of the object") {
    Tool tool;
    tool.add("A", {0, 0});
    {
        CommandScope edit(tool.editor.document, "Turn");
        edit.object(tool.editor.id("A")).set("transform.rotation", 45.0);
        REQUIRE(edit.commit().ok());
    }
    tool.drag(TransformTool::Move, TransformHandle::X, {0, 0}, {2, 0}, noSnap, HandleAxes::Object);
    checkNear(tool.transform("A").position(), {1, 1});
    const auto frame = handleFrame(tool.editor.document, tool.selection, TransformTool::Scale, HandleAxes::World);
    REQUIRE(frame);
    checkNear(frame->xAxis, normalized({1, 1}));  // scaling always uses them
}

TEST_CASE("rotation turns objects, and several of them around their centre") {
    Tool tool;
    tool.add("A", {-1, 0});
    tool.drag(TransformTool::Rotate, TransformHandle::Ring, {0, 0}, {-1, 1});
    CHECK(tool.transform("A").rotation() == Approx(90));
    checkNear(tool.transform("A").position(), {-1, 0});

    tool.add("B", {1, 0});
    tool.drag(TransformTool::Rotate, TransformHandle::Ring, {1, 0}, {0, 1});
    checkNear(tool.transform("A").position(), {0, -1});
    checkNear(tool.transform("B").position(), {0, 1});
    CHECK(tool.transform("A").rotation() == Approx(180));
    CHECK(tool.transform("B").rotation() == Approx(90));
}

TEST_CASE("rotation snaps to exact steps and counts whole turns") {
    Tool tool;
    tool.add("A", {0, 0});
    tool.drag(TransformTool::Rotate, TransformHandle::Ring, {1, 0}, rotated({1, 0}, toRadians(40)), snap);
    CHECK(tool.transform("A").rotation() == 45.0f);

    TransformDrag drag(tool.editor.document, tool.selection, TransformTool::Rotate, TransformHandle::Ring,
                       HandleAxes::World, {}, {1, 0});
    for (int degrees = 10; degrees <= 720; degrees += 10) {
        drag.update(rotated({1, 0}, toRadians(static_cast<float>(degrees))), noSnap);
    }
    REQUIRE(drag.commit().ok());
    CHECK(tool.transform("A").rotation() == Approx(765));
}

TEST_CASE("turning inside a mirrored parent follows the pointer") {
    Tool tool;
    const Id64 parent = tool.add("Parent", {0, 0});
    tool.selection.clear();
    tool.add("Child", {0, 0}, parent);
    {
        CommandScope edit(tool.editor.document, "Mirror");
        edit.object(parent).set("transform.scale", Vec2{-1, 1});
        REQUIRE(edit.commit().ok());
    }
    const Vec2 before = tool.transform("Child").worldMatrix().xAxis;
    tool.drag(TransformTool::Rotate, TransformHandle::Ring, {1, 0}, {0, 1});
    checkNear(tool.transform("Child").worldMatrix().xAxis, rotated(before, toRadians(90)));
}

TEST_CASE("scaling follows the handle, spreads several objects, and snaps") {
    Tool tool;
    tool.add("A", {-1, 0});
    tool.drag(TransformTool::Scale, TransformHandle::X, {0, 0}, {1, 0});  // twice the length of the handle
    checkNear(tool.transform("A").scale(), {2, 1});
    tool.add("B", {1, 0});
    tool.drag(TransformTool::Scale, TransformHandle::X, {1, 0}, {2, 0});
    checkNear(tool.transform("A").scale(), {4, 1});
    checkNear(tool.transform("B").scale(), {2, 1});
    checkNear(tool.transform("A").position(), {-2, 0});
    checkNear(tool.transform("B").position(), {2, 0});

    tool.selection.clear();
    tool.add("C", {0, 0});
    tool.drag(TransformTool::Scale, TransformHandle::Y, {0, 1}, {0, 1.26f}, snap);
    CHECK(tool.transform("C").scale() == Vec2{1, 13 * 0.1f});
    tool.drag(TransformTool::Scale, TransformHandle::X, {1, 0}, {0, 0}, snap);
    CHECK(std::abs(tool.transform("C").scale().x) == 0.1f);  // never nothing
}

TEST_CASE("the pointer finds the handle that it is on") {
    const HandleFrame frame{{10, 10}, {1, 0}, {0, 1}};
    const HandleSize size;
    CHECK(handleAt(frame, size, TransformTool::Move, {10.05f, 10}) == TransformHandle::Both);
    CHECK(handleAt(frame, size, TransformTool::Move, {10.8f, 10.05f}) == TransformHandle::X);
    CHECK(handleAt(frame, size, TransformTool::Scale, {10, 10.9f}) == TransformHandle::Y);
    CHECK(handleAt(frame, size, TransformTool::Move, {9.2f, 10}) == TransformHandle::None);
    CHECK(handleAt(frame, size, TransformTool::Rotate, {10, 9.05f}) == TransformHandle::Ring);
    CHECK(handleAt(frame, size, TransformTool::Rotate, {10, 10}) == TransformHandle::None);
    CHECK(handleAt(frame, size, TransformTool::Select, {10, 10}) == TransformHandle::None);
}

TEST_CASE("the sides and corners of an area are found, and its middle moves it") {
    const Rect area{-10, -5, 20, 10};
    const HandleSize size;
    CHECK(areaHandleAt(area, size, {-10.05f, 2}) == AreaHandle{-1, 0});
    CHECK(areaHandleAt(area, size, {9.95f, 5.05f}) == AreaHandle{1, 1});
    CHECK(areaHandleAt(area, size, {3, -5}) == AreaHandle{0, -1});
    CHECK(areaHandleAt(area, size, {0.1f, -0.1f}) == AreaHandle{0, 0});
    CHECK_FALSE(areaHandleAt(area, size, {4, 2}));
    CHECK_FALSE(areaHandleAt(area, size, {12, 5}));
}

TEST_CASE("the bounds of a camera are dragged by their sides in one step, and snap to the grid") {
    Tool tool;
    const auto id = createObject(tool.editor.document, "View", {}, {}, std::vector<std::string_view>{"Camera"});
    REQUIRE(id.ok());
    auto& camera = *tool.editor.find("View").getComponent<dalmatian::Camera>();
    camera.setBounds({-10, -5, 20, 10});
    const auto drag = [&](AreaHandle handle, Vec2 from, Vec2 to, SnapSettings settings = noSnap) {
        BoundsDrag drag(tool.editor.document, camera, handle, from);
        drag.update(lerp(from, to, 0.4f), settings);
        drag.update(to, settings);
        REQUIRE(drag.commit().ok());
        return camera.bounds();
    };
    const std::size_t before = tool.editor.document.history().commandCount();
    CHECK(drag({-1, 1}, {-10, 5}, {-12, 6}) == Rect{-12, -5, 22, 11});
    CHECK(tool.editor.document.history().commandCount() == before + 1);
    CHECK(drag({1, 0}, {10, 0}, {10.7f, 3}, snap) == Rect{-12, -5, 22.5f, 11});
    CHECK(drag({0, 0}, {0, 0}, {1.1f, 2}, snap) == Rect{-11, -3, 22.5f, 11});
    // A side does not pass the opposite one.
    CHECK(drag({0, -1}, {0, -3}, {0, 50}, snap) == Rect{-11, 7.5f, 22.5f, 0.5f});
}

TEST_CASE("the radius of a light is dragged by its circle") {
    Tool tool;
    const auto id = createObject(tool.editor.document, "Lamp", {}, {}, std::vector<std::string_view>{"PointLight"});
    REQUIRE(id.ok());
    const auto reaches = reachesOf(tool.editor.document, *id);
    REQUIRE(reaches.size() == 1);
    CHECK(reachAt(reaches, HandleSize(), {5, 0}));

    ReachDrag drag(tool.editor.document, reaches[0]);
    drag.update({0, 7.3f}, snap);
    REQUIRE(drag.commit().ok());

    CHECK(tool.editor.find("Lamp").getComponent<dalmatian::PointLight>()->radius() == 7.5f);
}

TEST_CASE("the distances of a positional sound are dragged by their circles") {
    Tool tool;
    const auto id = createObject(tool.editor.document, "Stream", {}, {}, std::vector<std::string_view>{"AudioSource"});
    REQUIRE(id.ok());
    auto& source = *tool.editor.find("Stream").getComponent<basset::AudioSource>();
    source.transform().setPosition({10, 0});
    CHECK(reachesOf(tool.editor.document, *id).empty());
    source.setPositional(true);

    const auto reaches = reachesOf(tool.editor.document, *id);
    REQUIRE(reaches.size() == 2);
    CHECK_FALSE(reachAt(reaches, HandleSize(), {10, 0}));
    const Reach* smallest = reachAt(reaches, HandleSize(), {10, 2.05f});
    const Reach* largest = reachAt(reaches, HandleSize(), {-10, 0});
    REQUIRE((smallest && largest));
    CHECK(smallest->property == "minDistance");
    CHECK(largest->property == "maxDistance");

    const std::size_t before = tool.editor.document.history().commandCount();
    ReachDrag drag(tool.editor.document, *largest);
    drag.update({-3, 0}, noSnap);
    drag.update({10, 6.7f}, snap);
    REQUIRE(drag.commit().ok());
    CHECK(source.maxDistance() == 6.5f);
    CHECK(source.minDistance() == 2.0f);
    CHECK(tool.editor.document.history().commandCount() == before + 1);
}
