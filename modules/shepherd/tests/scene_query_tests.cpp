#include "headless_editor.h"
#include "mutt/shepherd/object_commands.h"
#include "mutt/shepherd/scene_queries.h"

using namespace mutt;
using namespace mutt::shepherd;
using namespace mutt::shepherd::test;

using Ids = std::vector<Id64>;

namespace {
terrier::HeadlessOptions withSquare() { return {.files = {{"square.png", whiteSquare()}}}; }
}  // namespace

TEST_CASE("clicking finds the drawn objects from front to back") {
    HeadlessEditor editor(withSquare());
    const Id64 back = editor.createSprite("Back", {0, 0});
    const Id64 front = editor.createSprite("Front", {0.25f, 0});
    CHECK(objectsAt(editor.document, {0.2f, 0}) == Ids{front, back});
    CHECK(objectsAt(editor.document, {-0.4f, 0}) == Ids{back});
    CHECK(objectsAt(editor.document, {2, 0}).empty());

    // Turned by 45 degrees, the corners of the old square are empty.
    {
        CommandScope edit(editor.document, "Turn");
        edit.object(back).set("transform.rotation", 45.0);
        REQUIRE(edit.commit().ok());
    }
    CHECK(objectsAt(editor.document, {-0.45f, 0.45f}).empty());
    CHECK(objectsAt(editor.document, {-0.65f, 0}) == Ids{back});
}

TEST_CASE("clicking the same place again goes through the objects there") {
    const Ids objects{Id64{1}, Id64{2}, Id64{3}};
    CHECK(nextUnder(objects, Id64{9}) == Id64{1});
    CHECK(nextUnder(objects, Id64{1}) == Id64{2});
    CHECK(nextUnder(objects, Id64{3}) == Id64{1});
    CHECK_FALSE(nextUnder({}, Id64{1}));
}

TEST_CASE("objects that draw nothing have an icon that can be clicked") {
    HeadlessEditor editor(withSquare());
    editor.createSprite("Sprite", {0, 0});
    const Id64 empty = *createObject(editor.document, "Empty", {}, {0, 0});
    const std::string_view camera[] = {"Camera"};
    const Id64 eye = *createObject(editor.document, "Eye", {}, {5, 0}, camera);
    const Id64 hidden = *createObject(editor.document, "Hidden", {}, {5, 0});
    {
        CommandScope edit(editor.document, "Hide");
        edit.object(hidden).set("active", false);
        REQUIRE(edit.commit().ok());
    }
    const auto icons = sceneIcons(editor.document, {-10, -10, 20, 20});
    REQUIRE(icons.size() == 2);
    CHECK(icons[0].id == empty);
    CHECK(icons[1].kind == IconKind::Camera);
    CHECK(objectsAt(editor.document, {0.1f, 0}, {.iconRadius = 0.2f}).front() == empty);
    CHECK(objectsAt(editor.document, {5.1f, 0.1f}, {.iconRadius = 0.2f}) == Ids{eye});
    CHECK(objectsAt(editor.document, {5.1f, 0.1f}).empty());
}

TEST_CASE("a box selects everything that it touches") {
    HeadlessEditor editor(withSquare());
    const Id64 a = editor.createSprite("A", {0, 0});
    const Id64 b = editor.createSprite("B", {3, 0});
    CHECK(objectsIn(editor.document, {0.4f, -1, 1, 2}) == Ids{a});
    CHECK(objectsIn(editor.document, {0.4f, -1, 3, 2}) == Ids{b, a});
    CHECK(objectsIn(editor.document, {1, 1, 1, 1}).empty());
}

TEST_CASE("the bounds of a selection cover what is drawn and the places of empty objects") {
    HeadlessEditor editor(withSquare());
    const Id64 a = editor.createSprite("A", {0, 0});
    const Id64 child = editor.createSprite("Child", {2, 0}, a);
    const Id64 empty = *createObject(editor.document, "Empty", {}, {0, 5});
    CHECK(boundsOf(editor.document, Ids{child}) == Rect{1.5f, -0.5f, 1, 1});
    CHECK(boundsOf(editor.document, Ids{a}) == Rect{-0.5f, -0.5f, 3, 1});
    CHECK(boundsOf(editor.document, Ids{a, empty}) == Rect{-0.5f, -0.5f, 3, 5.5f});
    CHECK_FALSE(boundsOf(editor.document, Ids{Id64{7}}));
}
