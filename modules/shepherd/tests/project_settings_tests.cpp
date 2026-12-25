#include "mutt/shepherd/project_settings.h"

#include "headless_editor.h"
#include "mutt/dalmatian/sprite_renderer.h"
#include "mutt/shepherd/inspection.h"

using namespace mutt;
using namespace mutt::shepherd;
using namespace mutt::shepherd::test;
using Names = std::vector<std::string>;

namespace {

collie::Object data(const char* text) { return *collie::parse(text).value().asObject(); }

constexpr const char* projectText = R"({
  "format": "mutt.project", "version": 1, "name": "Game",
  "sections": {
    "rendering": { "layers": ["back", "default"] },
    "game": { "kept": true }
  }
})";

}  // namespace

TEST_CASE("project settings are saved at once, undone, and keep what they do not know") {
    HeadlessEditor editor({.files = {{"project.mutt", projectText}}});
    const auto read = [&] {
        return editor.engine.platform().files().readText(editor.engine.projectFolder() + "/project.mutt").value();
    };
    REQUIRE(changeSection(editor.document, "Change Time", "time", data(R"({"fixedRate": 50})")).ok());
    CHECK(read().find("\"fixedRate\": 50") != std::string::npos);
    CHECK(read().find("\"kept\": true") != std::string::npos);
    CHECK_FALSE(editor.document.isChanged());
    REQUIRE(editor.document.undo().ok());
    CHECK(read() == projectText);
    CHECK(editor.document.engine().project().section("time") == collie::Value(collie::Object()));
}

TEST_CASE("settings that a module refuses change nothing") {
    HeadlessEditor editor({.files = {{"project.mutt", projectText}}});
    CHECK_FALSE(changeSection(editor.document, "Change", "rendering", data(R"({"layers": []})")).ok());
    CHECK(editor.document.history().nextUndo() == nullptr);
    CHECK(namedChoices(editor.document.engine(), "renderLayers") == Names{"back", "default"});
    CHECK(loadProject(editor.engine.platform().files(), editor.engine.projectFolder())->section("rendering") ==
          editor.document.engine().project().section("rendering"));
}

TEST_CASE("renaming a layer keeps scenes working, and they take the new name when they are saved") {
    HeadlessEditor editor({.files = {{"project.mutt", projectText}, {"square.png", whiteSquare()}}});
    const Id64 hero = editor.createSprite("Hero", {});
    {
        CommandScope edit(editor.document, "Layer");
        edit.object(hero).set("SpriteRenderer.layer", std::string("back"));
        REQUIRE(edit.commit().ok());
    }
    REQUIRE(editor.document.saveAs("res://a.scene").ok());
    auto section = *editor.document.engine().project().section("rendering").asObject();
    REQUIRE(renameLayer(section, "back", "far").ok());
    REQUIRE(changeSection(editor.document, "Rename back", "rendering", section).ok());
    CHECK(namedChoices(editor.document.engine(), "renderLayers") == Names{"far", "default"});

    REQUIRE(editor.document.reload().ok());
    const auto& sprite = *editor.find("Hero").getComponent<dalmatian::SpriteRenderer>();
    CHECK(sprite.layer() == "back");
    REQUIRE(editor.document.save().ok());
    CHECK(sprite.layer() == "far");
    CHECK(editor.text().find("\"back\"") == std::string::npos);
    CHECK(editor.engine.log().errorCount() == 0);
}

TEST_CASE("renaming and removing layers updates what refers to them") {
    auto section = data(R"({"layers": ["a", "b", "c"], "ignore": [["a", "b"], ["c", "c"]], "aliases": {"old": "a"}})");
    REQUIRE(renameLayer(section, "a", "x").ok());
    CHECK(section == data(R"({"layers": ["x", "b", "c"], "ignore": [["x", "b"], ["c", "c"]],
                              "aliases": {"old": "x", "a": "x"}})"));
    CHECK_FALSE(renameLayer(section, "x", "b").ok());
    CHECK_FALSE(renameLayer(section, "x", "").ok());
    CHECK_FALSE(renameLayer(section, "missing", "y").ok());

    // Back to a name that is an alias.
    REQUIRE(renameLayer(section, "x", "a").ok());
    CHECK(section.find("aliases")->asObject()->find("a") == nullptr);

    REQUIRE(removeLayer(section, "a").ok());
    REQUIRE(removeLayer(section, "c").ok());
    CHECK(section == data(R"({"layers": ["b"]})"));
    CHECK_FALSE(removeLayer(section, "b").ok());
}

TEST_CASE("a layer that is sorted by height stays so when it is renamed or moved") {
    auto section = data(R"({"layers": ["ground", "world"]})");
    setVerticalLayer(section, "world", true);
    CHECK(section == data(R"({"layers": ["ground", {"name": "world", "sort": "vertical"}]})"));
    CHECK(isVerticalLayer(section, "world"));
    CHECK_FALSE(isVerticalLayer(section, "ground"));
    REQUIRE(renameLayer(section, "world", "town").ok());
    CHECK_FALSE(renameLayer(section, "ground", "town").ok());
    moveLayer(section, 1, 0);
    CHECK(layerNames(section) == std::vector<std::string>{"town", "ground"});
    CHECK(isVerticalLayer(section, "town"));
    setVerticalLayer(section, "town", false);
    CHECK(section == data(R"({"layers": ["town", "ground"], "aliases": {"world": "town"}})"));
    setVerticalLayer(section, "town", true);
    REQUIRE(removeLayer(section, "town").ok());
    CHECK(section == data(R"({"layers": ["ground"]})"));
}

TEST_CASE("the lighting of a layer is kept apart from its sorting") {
    auto section = data(R"({"layers": ["ground", "eyes"]})");
    CHECK(isLitLayer(section, "eyes"));
    setLitLayer(section, "eyes", false);
    CHECK(section == data(R"({"layers": ["ground", {"name": "eyes", "lit": false}]})"));
    CHECK_FALSE(isLitLayer(section, "eyes"));
    CHECK(isLitLayer(section, "ground"));
    setVerticalLayer(section, "eyes", true);
    CHECK(section == data(R"({"layers": ["ground", {"name": "eyes", "lit": false, "sort": "vertical"}]})"));
    setLitLayer(section, "eyes", true);
    CHECK(section == data(R"({"layers": ["ground", {"name": "eyes", "sort": "vertical"}]})"));
    setVerticalLayer(section, "eyes", false);
    CHECK(section == data(R"({"layers": ["ground", "eyes"]})"));
}

TEST_CASE("pairs of layers are switched on and off in either order") {
    auto section = data(R"({"layers": ["a", "b"]})");
    CHECK(layersInteract(section, "a", "b"));
    setLayersInteract(section, "a", "b", false);
    CHECK_FALSE(layersInteract(section, "b", "a"));
    CHECK(layersInteract(section, "a", "a"));
    setLayersInteract(section, "a", "b", false);
    CHECK(section.find("ignore")->asArray()->size() == 1);
    setLayersInteract(section, "b", "a", true);
    CHECK(section == data(R"({"layers": ["a", "b"]})"));
}

TEST_CASE("every input that is offered for an action can be bound to it") {
    for (const auto& [type, name] : {std::pair{vizsla::ActionType::Button, "button"},
                                     std::pair{vizsla::ActionType::Axis, "axis"},
                                     std::pair{vizsla::ActionType::Vector, "vector"}}) {
        const Names inputs = inputNames(type);
        CHECK(inputs.size() >= 2);
        for (const std::string& input : inputs) {
            CAPTURE(name, input);
            const std::string text = std::string(R"({"actions": {"a": {"type": ")") + name + R"(", "bindings": [")" +
                                     input + "\"]}}}";
            CHECK(vizsla::readInputSettings(collie::parse(text).value()).ok());
        }
    }
}

TEST_CASE("the next input that fits the action is recorded") {
    using namespace newfoundland;
    using vizsla::ActionType;
    const std::vector<PlatformEvent> events{MouseMoveEvent{}, KeyEvent{Key::A, false}, KeyEvent{Key::B, true, true},
                                            GamepadAxisEvent{1, GamepadAxis::LeftStickY, 0.2f},
                                            GamepadAxisEvent{1, GamepadAxis::RightStickY, -0.9f},
                                            GamepadAxisEvent{1, GamepadAxis::LeftTrigger, 0.8f},
                                            KeyEvent{Key::Space, true}};
    CHECK(recordedInput(events, ActionType::Vector) == "pad:RightStick");
    CHECK(recordedInput(events, ActionType::Axis) == "pad:RightStickY");
    // The direction of a stick presses a button.
    CHECK(recordedInput(events, ActionType::Button) == "pad:RightStickDown");
    CHECK(recordedInput(std::span(events).subspan(5), ActionType::Button) == "pad:LeftTrigger");
    CHECK(recordedInput(std::vector<PlatformEvent>{events.back()}, ActionType::Button) == "key:Space");
    CHECK(recordedInput(std::vector<PlatformEvent>{MouseButtonEvent{MouseButton::Right, true}}, ActionType::Button) ==
          "mouse:Right");
    CHECK(recordedInput(std::vector<PlatformEvent>{MouseWheelEvent{{0.0f, -1.0f}}}, ActionType::Button) ==
          "mouse:WheelDown");
    CHECK_FALSE(recordedInput(std::vector<PlatformEvent>{events.back()}, ActionType::Vector));
    CHECK_FALSE(recordedInput({}, ActionType::Button));
}

TEST_CASE("input contexts are added, renamed, and removed, and the built-in ones stay") {
    collie::Object input;
    CHECK(contextNames(input) == Names{"default", "ui"});
    REQUIRE(addContext(input, "vehicle").ok());
    CHECK_FALSE(addContext(input, "vehicle").ok());
    CHECK_FALSE(addContext(input, "ui").ok());
    CHECK_FALSE(addContext(input, "").ok());
    collie::Object brake;
    brake.set("type", "button");
    brake.set("bindings", collie::Array{"key:Space"});
    collie::Object actions;
    actions.set("brake", brake);
    setActionsOf(input, "vehicle", actions);
    REQUIRE(renameContext(input, "vehicle", "car").ok());
    CHECK_FALSE(renameContext(input, "ui", "menu").ok());
    CHECK(contextNames(input) == Names{"default", "ui", "car"});
    CHECK(actionsOf(input, "car") == actions);
    CHECK(actionsOf(input, "default").empty());
    CHECK(vizsla::readInputSettings(input).ok());
    CHECK_FALSE(removeContext(input, "default").ok());
    REQUIRE(removeContext(input, "car").ok());
    CHECK(input.empty());
}

TEST_CASE("only the actions of the UI that differ from the usual ones are written") {
    collie::Object input;
    collie::Object actions = actionsOf(input, "ui");
    REQUIRE(actions.contains("uiAccept"));
    setActionsOf(input, "ui", actions);
    CHECK(input.empty());
    actions.find("uiAccept")->asObject()->set("bindings", collie::Array{"key:E"});
    setActionsOf(input, "ui", actions);
    CHECK(input.find("contexts")->asObject()->find("ui")->asObject()->find("actions")->asObject()->size() == 1);
    CHECK(actionsOf(input, "ui") == actions);
    CHECK(vizsla::readInputSettings(input).ok());
}

TEST_CASE("audio groups of the project can be renamed, but not the built-in ones") {
    collie::Object audio = *collie::parse(R"({"groups": {"music": {"volume": 0.5}, "voices": {"volume": 1}}})")->asObject();
    REQUIRE(renameGroup(audio, "voices", "speech").ok());
    CHECK(audio.find("groups")->asObject()->contains("speech"));
    CHECK_FALSE(renameGroup(audio, "music", "tunes").ok());
    CHECK_FALSE(renameGroup(audio, "speech", "effects").ok());
    CHECK_FALSE(renameGroup(audio, "speech", "master").ok());
}

TEST_CASE("languages are added, renamed, and removed, and one of them is always the default") {
    collie::Object section;
    CHECK(defaultLanguage(section).empty());
    REQUIRE(addLanguage(section, {"en", {{}, "res://en.strings"}}).ok());
    REQUIRE(addLanguage(section, {"de", {{}, "res://de.strings"}}).ok());
    CHECK_FALSE(addLanguage(section, {"de", {{}, "res://other.strings"}}).ok());
    CHECK_FALSE(addLanguage(section, {"", {{}, "res://other.strings"}}).ok());
    CHECK(defaultLanguage(section) == "en");

    REQUIRE(renameLanguage(section, "en", "en-GB").ok());
    CHECK_FALSE(renameLanguage(section, "en-GB", "de").ok());
    CHECK(defaultLanguage(section) == "en-GB");
    REQUIRE(languagesOf(section).size() == 2);
    CHECK(languagesOf(section)[0].name == "en-GB");
    CHECK(languagesOf(section)[0].file.path == "res://en.strings");

    removeLanguage(section, "en-GB");
    CHECK(defaultLanguage(section) == "de");
    removeLanguage(section, "de");
    CHECK(section.empty());
}
