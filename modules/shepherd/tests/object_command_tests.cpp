#include "headless_editor.h"
#include "mutt/dalmatian/camera.h"
#include "mutt/shepherd/object_commands.h"
#include "mutt/shepherd/selection.h"

using namespace mutt;
using namespace mutt::shepherd;
using namespace mutt::shepherd::test;

namespace {

std::vector<std::string> namesUnder(const GameObject* parent, const Document& document) {
    std::vector<std::string> names;
    for (const auto& child : parent ? parent->children() : document.scene().roots()) {
        names.push_back(child->name());
    }
    return names;
}
using Names = std::vector<std::string>;

Id64 createIn(HeadlessEditor& editor, const std::string& name, Id64 parent) {
    const auto id = createObject(editor.document, name, parent);
    REQUIRE(id.ok());
    return *id;
}

}  // namespace

TEST_CASE("a new object appears at a world position under its parent") {
    HeadlessEditor editor;
    const Id64 parent = *createObject(editor.document, "Parent", {}, {10, 0});
    const std::string_view components[] = {"BoxCollider"};
    const auto child = createObject(editor.document, "Child", parent, {12, 3}, components);
    REQUIRE(child.ok());
    CHECK(editor.find("Child").transform().position() == Vec2{2, 3});
    CHECK(editor.find("Child").transform().worldPosition() == Vec2{12, 3});
    CHECK(editor.component("Child", "BoxCollider"));
}

TEST_CASE("only the topmost of the selected objects are considered") {
    HeadlessEditor editor;
    const Id64 parent = editor.create("Parent");
    const Id64 child = createIn(editor, "Child", parent);
    const Id64 other = editor.create("Other");
    const std::vector<Id64> selected{other, child, parent, Id64::random()};
    CHECK(topmost(editor.document, selected) == std::vector<Id64>{parent, other});
}

TEST_CASE("the selection survives deleting and undo") {
    HeadlessEditor editor;
    Selection selection;
    const Id64 a = editor.create("A");
    const Id64 b = editor.create("B");
    selection.set({a, b});
    REQUIRE(deleteObjects(editor.document, std::vector{b}).ok());
    CHECK(selection.existing(editor.document) == std::vector{a});
    REQUIRE(editor.document.undo().ok());
    CHECK(selection.existing(editor.document) == std::vector{a, b});

    selection.add(a);  // it becomes the most recent one
    CHECK(std::vector(selection.ids().begin(), selection.ids().end()) == std::vector{b, a});
    selection.toggle(b);
    CHECK_FALSE(selection.contains(b));
}

TEST_CASE("a duplicated group refers to its own copies and is placed beside the originals") {
    HeadlessEditor editor;
    const Id64 hero = editor.create("Hero");
    const Id64 sword = createIn(editor, "Sword", hero);
    editor.create("Last");
    {
        CommandScope edit(editor.document, "Refer");
        auto camera = edit.object(sword);
        camera.addComponent("Camera");
        camera.set("Camera.follow", editor.reference("Hero"));
        edit.object(hero).addComponent("Camera");
        edit.object(hero).set("Camera.follow", editor.reference("Last"));
        REQUIRE(edit.commit().ok());
    }
    const std::string before = editor.text();

    const auto copies = duplicateObjects(editor.document, std::vector{hero, sword});
    REQUIRE(copies.ok());
    REQUIRE(copies->size() == 1);
    CHECK(namesUnder(nullptr, editor.document) == Names{"Hero", "Hero", "Last"});
    const GameObject& copy = *editor.document.scene().roots()[1];
    CHECK(copy.fileId() == copies->front());
    REQUIRE(namesUnder(&copy, editor.document) == Names{"Sword"});
    const GameObject& copiedSword = *copy.children()[0];
    CHECK(copiedSword.fileId() != sword);
    CHECK(copiedSword.getComponent<dalmatian::Camera>()->follow() == copy.handle());
    CHECK(copiedSword.getComponent<dalmatian::Camera>()->fileId() != editor.component("Sword", "Camera"));
    // The target is outside the group, but in the same scene.
    CHECK(copy.getComponent<dalmatian::Camera>()->follow() == editor.find("Last").handle());

    const std::string after = editor.text();
    REQUIRE(editor.document.undo().ok());
    CHECK(editor.text() == before);
    REQUIRE(editor.document.redo().ok());
    CHECK(editor.text() == after);
}

TEST_CASE("objects pasted into another scene lose references to what is not there") {
    HeadlessEditor first;
    HeadlessEditor second;
    const Id64 parent = first.create("Parent");
    const Id64 hero = createIn(first, "Hero", parent);
    {
        CommandScope edit(first.document, "Refer");
        edit.object(hero).addComponent("Camera");
        edit.object(hero).set("Camera.follow", first.reference("Parent"));
        REQUIRE(edit.commit().ok());
    }
    const auto text = copyObjects(first.document, std::vector{hero});
    REQUIRE(text.ok());
    CHECK(isClipboardText(*text));

    second.engine.log().clear();
    REQUIRE(pasteObjects(second.document, *text).ok());
    CHECK(namesUnder(nullptr, second.document).back() == "Hero");
    CHECK_FALSE(second.find("Hero").getComponent<dalmatian::Camera>()->follow());
    CHECK(second.engine.log().messages().empty());
}

TEST_CASE("cut objects return to their old parent") {
    HeadlessEditor editor;
    const Id64 parent = editor.create("Parent");
    const Id64 child = createIn(editor, "Child", parent);
    createIn(editor, "Sibling", parent);
    const auto text = copyObjects(editor.document, std::vector{child});
    REQUIRE(deleteObjects(editor.document, std::vector{child}).ok());
    REQUIRE(pasteObjects(editor.document, *text).ok());
    CHECK(namesUnder(&editor.find("Parent"), editor.document) == Names{"Sibling", "Child"});
}

TEST_CASE("a component of an unknown type is copied with its references") {
    HeadlessEditor editor({.files = {{"a.scene", R"({"format": "mutt.scene", "version": 1, "objects": [
        {"id": "0000000000000001", "name": "Visitor", "components": [
            {"id": "00000000000000a1", "type": "Spaceship", "properties": {"home": {"$object": "0000000000000001"}}}]}]})"}}});
    REQUIRE(editor.document.open("res://a.scene").ok());
    const auto copies = duplicateObjects(editor.document, std::vector{editor.id("Visitor")});
    REQUIRE(copies.ok());
    CHECK(editor.text().find("\"$object\": \"" + copies->front().toString() + "\"") != std::string::npos);
}

TEST_CASE("text that is no copy of objects is refused without a change") {
    HeadlessEditor editor;
    editor.create("Only");
    const std::string before = editor.text();
    CHECK_FALSE(isClipboardText("hello"));
    for (const char* text : {"hello", R"({"format": "mutt.clipboard", "version": 1})",
                             R"({"format": "mutt.clipboard", "version": 1, "objects": [1]})",
                             R"({"format": "mutt.clipboard", "version": 1, "objects": [{"id": "x"}]})",
                             R"({"format": "mutt.clipboard", "version": 1, "objects": [
                                 {"id": "0000000000000001"}, {"id": "0000000000000001"}]})",
                             R"({"format": "mutt.clipboard", "version": 1, "objects": [
                                 {"id": "0000000000000001", "active": 3}]})"}) {
        INFO(text);
        CHECK_FALSE(pasteObjects(editor.document, text).ok());
        CHECK(editor.text() == before);
    }
}

TEST_CASE("moved objects land in front of the child that was at the index") {
    HeadlessEditor editor;
    std::vector<Id64> ids;
    for (const char* name : {"A", "B", "C", "D"}) {
        ids.push_back(editor.create(name));
    }
    const auto order = [&] { return namesUnder(nullptr, editor.document); };
    REQUIRE(moveObjects(editor.document, std::vector{ids[0]}, {}, 2).ok());
    CHECK(order() == Names{"B", "A", "C", "D"});
    REQUIRE(moveObjects(editor.document, std::vector{ids[3], ids[0]}, {}, 0).ok());
    CHECK(order() == Names{"A", "D", "B", "C"});
    REQUIRE(moveObjects(editor.document, std::vector{ids[0], ids[3]}, {}, -1).ok());
    CHECK(order() == Names{"B", "C", "A", "D"});

    REQUIRE(moveObjects(editor.document, std::vector{ids[0], ids[3]}, ids[1], 0).ok());
    CHECK(order() == Names{"B", "C"});
    CHECK(namesUnder(&editor.find("B"), editor.document) == Names{"A", "D"});
    // An object cannot become its own descendant.
    CHECK_FALSE(moveObjects(editor.document, std::vector{ids[1]}, ids[0]).ok());
    CHECK(order() == Names{"B", "C"});
}

TEST_CASE("a new parent keeps the place in the world, or the local values if asked") {
    HeadlessEditor editor;
    const Id64 parent = *createObject(editor.document, "Parent", {}, {5, 0});
    const Id64 a = *createObject(editor.document, "A", {}, {1, 1});
    const Id64 b = *createObject(editor.document, "B", {}, {1, 1});
    REQUIRE(moveObjects(editor.document, std::vector{a}, parent).ok());
    REQUIRE(moveObjects(editor.document, std::vector{b}, parent, -1, Keep::Local).ok());
    CHECK(editor.find("A").transform().worldPosition() == Vec2{1, 1});
    CHECK(editor.find("B").transform().worldPosition() == Vec2{6, 1});
}

TEST_CASE("a duplicated prefab instance is an instance, and keeps its IDs when the scene is saved") {
    terrier::HeadlessOptions options;
    options.files["tank.prefab"] = R"({"format": "mutt.prefab", "version": 1, "objects": [
        {"id": "00000000000000a1", "name": "Tank", "components": [{"id": "00000000000000b1", "type": "Camera",
         "properties": {"follow": {"$object": "00000000000000a2"}}}]},
        {"id": "00000000000000a2", "name": "Turret", "parent": "00000000000000a1"}]})";
    HeadlessEditor editor(std::move(options));
    const auto created = editor.document.world().instantiate("res://tank.prefab");
    REQUIRE(created.ok());

    const auto copies = duplicateObjects(editor.document, std::vector{(*created)->fileId()});

    REQUIRE(copies.ok());
    const GameObject& copy = *editor.document.find(copies->front());
    REQUIRE(copy.prefab());
    const GameObject& turret = *copy.findChild("Turret");
    const auto* camera = copy.getComponent<dalmatian::Camera>();
    CHECK(editor.document.world().find(camera->follow()) == &turret);
    CHECK(turret.fileId() == corgi::idInInstance(copy.fileId(), *Id64::parse("00000000000000a2")));

    const std::string text = editor.text();
    CHECK(text.find("Turret") == std::string::npos);
    auto world = editor.engine.engine().createWorld();
    REQUIRE(world->loadSceneText(text, "res://copy.scene").ok());
    CHECK(world->objectCount() == 4);
    CHECK(world->scene().roots()[1]->findChild("Turret")->fileId() == turret.fileId());

    // An undo and redo in between changes nothing.
    REQUIRE(editor.document.undo().ok());
    REQUIRE(editor.document.redo().ok());
    CHECK(editor.text() == text);
}

TEST_CASE("moving a persistent object into another one ends its persistence, and undo restores it") {
    HeadlessEditor editor;
    const Id64 parent = editor.create("Parent");
    const Id64 music = editor.create("Music");
    {
        CommandScope edit(editor.document, "Change Persistent");
        edit.object(music).set("persistent", true);
        REQUIRE(edit.commit().ok());
    }
    const std::string before = editor.text();
    CHECK(before.find("\"persistent\": true") != std::string::npos);

    REQUIRE(moveObjects(editor.document, std::vector{music}, parent, 0).ok());
    CHECK_FALSE(editor.find("Music").persistent());
    {
        CommandScope edit(editor.document, "Change Persistent");
        edit.object(music).set("persistent", true);
        CHECK_FALSE(edit.commit().ok());
    }
    REQUIRE(editor.document.undo().ok());
    CHECK(editor.text() == before);
}

namespace {

struct Ground : HeadlessEditor {
    // A box with a collider of one unit.
    Id64 box(const char* name, Vec2 position, Id64 parent = {}) {
        const std::vector<std::string_view> components{"BoxCollider"};
        const auto created = createObject(document, name, parent, position, components);
        REQUIRE(created.ok());
        return *created;
    }
    std::vector<std::string> drop(std::vector<Id64> ids) {
        const auto stay = dropToGround(document, ids);
        INFO((stay.ok() ? "" : stay.error().text()));
        REQUIRE(stay.ok());
        return *stay;
    }
    Vec2 place(Id64 id) const { return document.find(id)->transform().worldPosition(); }
};

}  // namespace

TEST_CASE("the selected objects are dropped to the ground in one step") {
    Ground editor;
    editor.box("Ground", {0, 0});
    editor.box("Ground 2", {2, 1});
    const Id64 parent = editor.box("Crate", {0, 5});
    const Id64 child = editor.box("Child", {0, 4}, parent);
    const Id64 other = editor.box("Other", {2, 5});
    const Id64 lost = editor.box("Lost", {9, 5});
    const std::string before = editor.text();

    CHECK(editor.drop({parent, child, other, lost}) == std::vector<std::string>{"Lost"});
    CHECK(distance(editor.place(child), {0, 1}) < 1e-4f);
    CHECK(distance(editor.place(parent), {0, 2}) < 1e-4f);
    CHECK(distance(editor.place(other), {2, 2}) < 1e-4f);
    CHECK(editor.place(lost) == Vec2{9, 5});
    const std::string after = editor.text();

    REQUIRE(editor.document.undo().ok());
    CHECK(editor.text() == before);
    REQUIRE(editor.document.redo().ok());
    CHECK(editor.text() == after);
}

TEST_CASE("an object on the ground is not changed by dropping it") {
    Ground editor;
    editor.box("Ground", {0, 0});
    const Id64 crate = editor.box("Crate", {0, 5});
    editor.drop({crate});
    const auto count = editor.document.history().commandCount();
    CHECK(editor.drop({crate}).empty());
    CHECK(editor.document.history().commandCount() == count);
}

TEST_CASE("a child is dropped straight down below a parent that is turned") {
    Ground editor;
    editor.box("Ground", {3, 0});
    CommandScope edit(editor.document, "Create");
    auto parent = edit.createObject("Parent");
    parent.set("transform.rotation", 90.0f);
    REQUIRE(edit.commit().ok());
    const Id64 crate = editor.box("Crate", {3, 5}, parent.id());
    editor.drop({crate});
    CHECK(distance(editor.place(crate), {3, 1}) < 1e-4f);
}

TEST_CASE("an object without a collider is dropped with its picture") {
    terrier::HeadlessOptions options;
    options.files["square.png"] = whiteSquare();
    HeadlessEditor editor(std::move(options));
    const std::vector<std::string_view> components{"BoxCollider"};
    REQUIRE(createObject(editor.document, "Ground", {}, {}, components).ok());
    const Id64 tree = editor.createSprite("Tree", {0, 5});
    REQUIRE(dropToGround(editor.document, std::vector{tree}).ok());
    CHECK(distance(editor.document.find(tree)->transform().position(), {0, 1}) < 1e-4f);
}
