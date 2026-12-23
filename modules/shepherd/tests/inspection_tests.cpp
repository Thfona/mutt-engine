#include <algorithm>

#include "headless_editor.h"
#include "mutt/shepherd/inspection.h"
#include "mutt/shepherd/object_commands.h"

using namespace mutt;
using namespace mutt::shepherd;
using namespace mutt::shepherd::test;

using Ids = std::vector<Id64>;

namespace {

const ComponentGroup& group(const std::vector<ComponentGroup>& groups, std::string_view name, int number = 0) {
    for (const ComponentGroup& candidate : groups) {
        if (candidate.name == name && number-- == 0) {
            return candidate;
        }
    }
    FAIL("there is no " << name);
    return groups.front();
}

std::vector<std::string> names(const std::vector<ComponentGroup>& groups) {
    std::vector<std::string> result;
    for (const ComponentGroup& candidate : groups) {
        result.push_back(candidate.name);
    }
    return result;
}

Id64 create(HeadlessEditor& editor, const std::string& name, std::vector<std::string_view> components) {
    const auto id = createObject(editor.document, name, {}, {}, components);
    REQUIRE(id.ok());
    return *id;
}

}  // namespace

TEST_CASE("only components that all selected objects have are shown") {
    HeadlessEditor editor;
    const Id64 a = create(editor, "A", {"BoxCollider", "SpriteRenderer", "BoxCollider"});
    const Id64 b = create(editor, "B", {"Camera", "BoxCollider"});
    const auto both = commonComponents(editor.document, Ids{a, b});
    CHECK(names(both) == std::vector<std::string>{"Transform", "BoxCollider"});
    CHECK(both[0].isTransform);
    CHECK(both[1].targets.size() == 2);
    CHECK(names(commonComponents(editor.document, Ids{a})) ==
          std::vector<std::string>{"Transform", "BoxCollider", "SpriteRenderer", "BoxCollider"});
    CHECK(commonComponents(editor.document, {}).empty());
}

TEST_CASE("part of a value changes on every object while the rest stays different") {
    HeadlessEditor editor;
    const Id64 a = *createObject(editor.document, "A", {}, {1, 10});
    const Id64 b = *createObject(editor.document, "B", {}, {2, 20});
    const auto groups = commonComponents(editor.document, Ids{a, b});
    const collie::Property& position = *groups[0].type->findProperty("position");
    CHECK_FALSE(allEqual(propertyValues(editor.document, groups[0], position)));
    {
        CommandScope edit(editor.document, "Change Position");
        changeProperty(edit, editor.document, groups[0], position, [](const collie::Var& old) {
            Vec2 value = *old.get<Vec2>();
            value.x = 5;
            return value;
        });
        REQUIRE(edit.commit().ok());
    }
    CHECK(editor.find("A").transform().position() == Vec2{5, 10});
    CHECK(editor.find("B").transform().position() == Vec2{5, 20});
    {
        CommandScope edit(editor.document, "Reset Position");
        resetProperty(edit, groups[0], position);
        REQUIRE(edit.commit().ok());
    }
    CHECK(editor.find("B").transform().position() == Vec2{});
    CHECK(allEqual(propertyValues(editor.document, groups[0], position)));
}

// Every property of every built-in component goes through the same functions that the Inspector calls.
TEST_CASE("every property can be read, changed, reset, and undone") {
    HeadlessEditor editor({.files = {{"square.png", whiteSquare()}, {"a.lua", "return {}"},
                                     {"a.anim", R"({"format": "mutt.animation", "version": 1,
                                         "texture": {"path": "res://square.png"},
                                         "frames": [{"region": [0, 0, 8, 8], "duration": 0.1}]})"},
                                     {"a.tileset", R"({"format": "mutt.tileset", "version": 1,
                                         "texture": {"path": "res://square.png"}, "tileSize": [8, 8]})"}}});
    Document& document = editor.document;
    editor.create("Target");
    const auto& registry = document.world().registry();
    const auto changed = [&](const collie::Property& property, const collie::Var& present) -> collie::Var {
        const collie::PropertyType& type = property.type;
        collie::PropertyType filled = type;  // an optional value starts like any other
        filled.optional = false;
        const collie::Var old = present.isNull() ? initialValue(filled) : present;
        switch (type.kind) {
            case collie::Kind::Bool: return !*old.get<bool>();
            case collie::Kind::Int32:
            case collie::Kind::Int64: return *old.get<std::int64_t>() + 1;
            case collie::Kind::Float:
            case collie::Kind::Double: return property.max && *old.get<double>() >= *property.max
                                                  ? *old.get<double>() - 0.5 : *old.get<double>() + 0.5;
            case collie::Kind::String: return "another";
            case collie::Kind::Vec2: return *old.get<Vec2>() + Vec2{0.5f, 0.25f};
            case collie::Kind::Rect: return Rect{1, 2, 3, 4};
            case collie::Kind::Color: return Color{0.5f, 0.25f, 0.0f, 1.0f};
            case collie::Kind::Enum: {
                const auto& values = type.type->enumerators;
                return *old.get<std::string>() == values.front().first ? values.back().first : values.front().first;
            }
            case collie::Kind::Object:
            case collie::Kind::Component: return referenceTo(document, type, editor.id("Target")).value();
            case collie::Kind::Asset: {
                const auto entries = document.world().assets().entriesOfType(type.assetType);
                REQUIRE_FALSE(entries.empty());
                return editor.asset(entries.front()->path.c_str(), type.assetType.c_str());
            }
            case collie::Kind::Array: return collie::VarList{Vec2{0, 0}, Vec2{1, 0}, Vec2{1, 1}, Vec2{0, 1}};
            default: return {};
        }
    };
    int count = 0;
    for (const ComponentChoice& choice : componentChoices(registry)) {
        const Id64 id = create(editor, choice.name, {choice.name});
        for (const ComponentGroup& shown : commonComponents(document, Ids{id})) {
            for (const collie::Property& property : shown.type->properties) {
                if (!isPartOfScene(property) || property.type.kind == collie::Kind::Raw) {
                    continue;
                }
                INFO(shown.name << "." << property.name);
                const std::string before = editor.text();
                const auto old = propertyValues(document, shown, property);
                REQUIRE(old.size() == 1);
                CHECK(old[0] == property.defaultValue);
                const auto apply = [&](const std::function<void(CommandScope&)>& change) {
                    CommandScope edit(document, "Change");
                    change(edit);
                    const auto result = edit.commit();
                    INFO((result ? "" : result.error().text()));
                    REQUIRE(result.ok());
                };
                apply([&](CommandScope& edit) {
                    changeProperty(edit, document, shown, property,
                                   [&](const collie::Var& value) { return changed(property, value); });
                });
                CHECK(propertyValues(document, shown, property) != old);
                CHECK(editor.text() != before);
                apply([&](CommandScope& edit) { resetProperty(edit, shown, property); });
                CHECK(editor.text() == before);
                REQUIRE(document.undo().ok());
                CHECK(propertyValues(document, shown, property) != old);
                REQUIRE(document.undo().ok());
                CHECK(editor.text() == before);
                ++count;
            }
        }
    }
    CHECK(count > 50);
}

TEST_CASE("components are offered by category and found by name") {
    HeadlessEditor editor;
    const auto choices = componentChoices(editor.document.world().registry());
    CHECK(std::ranges::is_sorted(choices, {}, &ComponentChoice::category));
    CHECK(std::ranges::find(choices, "BoxCollider", &ComponentChoice::name)->category == "Physics");
    CHECK(std::ranges::find(choices, "Transform", &ComponentChoice::name) == choices.end());
    CHECK(std::ranges::find(choices, "Collider", &ComponentChoice::name) == choices.end());  // only a base
    CHECK(matchesSearch("BoxCollider", "coll"));
    CHECK(matchesSearch("BoxCollider", ""));
    CHECK_FALSE(matchesSearch("BoxCollider", "circle"));
}

TEST_CASE("layers are offered from the project") {
    HeadlessEditor editor({.files = {{"project.mutt", R"({"format": "mutt.project", "version": 1, "name": "Game",
        "sections": {"rendering": {"layers": ["back", "default"]}, "physics": {"layers": ["default", "enemy"]}}})"}}});
    Engine& engine = editor.engine.engine();
    CHECK(namedChoices(engine, "renderLayers") == std::vector<std::string>{"back", "default"});
    CHECK(namedChoices(engine, "collisionLayers") == std::vector<std::string>{"default", "enemy"});
    CHECK(namedChoices(engine, "other").empty());
}

TEST_CASE("references are offered and accept only what fits") {
    HeadlessEditor editor;
    create(editor, "Hero", {"BoxCollider"});
    create(editor, "Eye", {"Camera"});
    const auto& registry = editor.document.world().registry();
    const collie::PropertyType object{.kind = collie::Kind::Object};
    const collie::PropertyType camera{.kind = collie::Kind::Component, .type = registry.findByName("Camera")};
    CHECK(referenceChoices(editor.document, object).size() == 2);
    const auto cameras = referenceChoices(editor.document, camera);
    REQUIRE(cameras.size() == 1);
    CHECK(cameras[0].label == "Eye (Camera)");
    CHECK(referenceLabel(editor.document, cameras[0].value) == "Eye (Camera)");
    CHECK_FALSE(referenceTo(editor.document, camera, editor.id("Hero")));
    CHECK(referenceLabel(editor.document, *referenceTo(editor.document, object, editor.id("Hero"))) == "Hero");
}

TEST_CASE("removing a component that another one needs is refused with its name") {
    HeadlessEditor editor;
    const Id64 id = create(editor, "A", {"Animator"});
    CommandScope edit(editor.document, "Remove");
    removeComponents(edit, group(commonComponents(editor.document, Ids{id}), "SpriteRenderer"));
    const auto result = edit.commit();
    REQUIRE_FALSE(result.ok());
    CHECK(result.error().text().find("Animator") != std::string::npos);
    CHECK(editor.component("A", "SpriteRenderer"));
}

TEST_CASE("objects with a missing asset or an unknown component have a problem") {
    HeadlessEditor editor({.files = {{"a.scene", R"({"format": "mutt.scene", "version": 1, "objects": [
        {"id": "0000000000000001", "name": "Fine", "components": []},
        {"id": "0000000000000002", "name": "Lost", "components": [
            {"id": "00000000000000a1", "type": "SpriteRenderer", "properties": {"sprite": {"path": "res://gone.png"}}}]},
        {"id": "0000000000000003", "name": "Alien", "components": [
            {"id": "00000000000000a2", "type": "Spaceship", "properties": {}}]}]})"}}});
    REQUIRE(editor.document.open("res://a.scene").ok());
    CHECK(problemOf(editor.find("Fine")).empty());
    CHECK(problemOf(editor.find("Lost")).find("res://gone.png") != std::string::npos);
    CHECK_FALSE(problemOf(editor.find("Alien")).empty());
    const auto groups = commonComponents(editor.document, Ids{editor.id("Alien")});
    CHECK(group(groups, "Spaceship").type == nullptr);
}
