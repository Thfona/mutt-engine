#include "headless_editor.h"

using namespace mutt;
using namespace mutt::shepherd;
using namespace mutt::shepherd::test;

namespace {

const char* const alienScene = R"({
  "format": "mutt.scene",
  "version": 2,
  "objects": [
    {
      "id": "0000000000000001",
      "name": "Visitor",
      "components": [
        {
          "id": "00000000000000a1",
          "type": "Spaceship",
          "properties": {
            "crew": [1, 2],
            "home": {
              "$object": "0000000000000001"
            }
          }
        }
      ]
    }
  ]
}
)";

std::string fileText(const HeadlessEditor& editor, const std::string& name) {
    return const_cast<HeadlessEditor&>(editor).engine.engine().assets().readText("res://" + name).value();
}

}  // namespace

TEST_CASE("a new scene has a camera and is saved where it is told") {
    HeadlessEditor editor;
    editor.document.create();
    CHECK_FALSE(editor.document.isChanged());
    CHECK(editor.component("Camera", "Camera"));
    CHECK_FALSE(editor.document.save().ok());  // it has no path yet

    REQUIRE(editor.document.saveAs("res://scenes/level.scene").ok());
    CHECK(editor.document.path() == "res://scenes/level.scene");
    CHECK(fileText(editor, "scenes/level.scene") == editor.text());
}

TEST_CASE("a scene is only saved inside the project") {
    HeadlessEditor editor;
    editor.document.create();
    CHECK_FALSE(editor.document.saveAs("res://../level.scene").ok());
    CHECK_FALSE(editor.document.saveAs("user://level.scene").ok());
    CHECK_FALSE(editor.document.saveAs("res://level.txt").ok());
}

TEST_CASE("undoing back to the saved state clears the change mark") {
    HeadlessEditor editor;
    editor.document.create();
    editor.create("a");
    CHECK(editor.document.isChanged());
    REQUIRE(editor.document.saveAs("res://a.scene").ok());
    CHECK_FALSE(editor.document.isChanged());
    editor.create("b");
    CHECK(editor.document.isChanged());
    REQUIRE(editor.document.undo().ok());
    CHECK_FALSE(editor.document.isChanged());
}

TEST_CASE("a saved scene runs in the engine with the same values") {
    HeadlessEditor editor;
    editor.document.create();
    {
        CommandScope edit(editor.document, "Build");
        auto ball = edit.createObject("Ball");
        ball.set("transform.position", Vec2{3, 4});
        ball.addComponent("CircleCollider");
        ball.set("CircleCollider.radius", 0.75);
        REQUIRE(edit.commit().ok());
    }
    REQUIRE(editor.document.saveAs("res://a.scene").ok());

    REQUIRE(editor.engine.engine().assets().openIndex(labrador::IndexSource::Scan).ok());
    const auto& world = editor.engine.loadScene("res://a.scene");
    CHECK(corgi::writeScene(world.scene()).value() == editor.text());
    CHECK(world.scene().find("Ball")->transform().position() == Vec2{3, 4});
}

TEST_CASE("a scene that does not load leaves the open one alone") {
    HeadlessEditor editor({.files = {{"broken.scene", R"({"format": "mutt.scene", "version": 1, "objects": 5})"}}});
    editor.document.create();
    editor.create("a");
    const std::string before = editor.text();
    CHECK_FALSE(editor.document.open("res://broken.scene").ok());
    CHECK_FALSE(editor.document.open("res://missing.scene").ok());
    CHECK(editor.text() == before);
    CHECK(editor.document.history().nextUndo());
}

TEST_CASE("components of a missing C++ module are kept unchanged") {
    HeadlessEditor editor({.files = {{"alien.scene", alienScene}}});
    REQUIRE(editor.document.open("res://alien.scene").ok());
    CHECK_FALSE(editor.document.isChanged());
    REQUIRE(editor.document.save().ok());
    CHECK(fileText(editor, "alien.scene") == alienScene);

    editor.create("Neighbour");
    {
        CommandScope edit(editor.document, "Delete");
        edit.object(editor.id("Visitor")).destroy();
        REQUIRE(edit.commit().ok());
    }
    REQUIRE(editor.document.undo().ok());
    REQUIRE(editor.document.undo().ok());
    CHECK(editor.text() == alienScene);
}

TEST_CASE("a scene from an older version is converted, and its file changes only when it is saved") {
    const std::string old = R"({"format": "mutt.scene", "version": 1, "objects": []})";
    HeadlessEditor editor({.files = {{"old.scene", old}}});
    REQUIRE(editor.document.open("res://old.scene").ok());
    CHECK(editor.engine.log().contains("res://old.scene was saved by an older version of the engine"));
    CHECK(fileText(editor, "old.scene") == old);
    REQUIRE(editor.document.save().ok());
    CHECK(fileText(editor, "old.scene").find("\"version\": 2") != std::string::npos);
}
