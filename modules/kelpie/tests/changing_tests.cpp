#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <format>
#include <map>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "mutt/dachshund/tilemap.h"
#include "mutt/shepherd/command.h"
#include "mutt/shepherd/document.h"
#include "project_copy.h"
#include "tool_runner.h"

using namespace mutt;
using namespace mutt::kelpie;
using namespace mutt::kelpie::test;
using collie::Array;
using collie::Object;
using collie::Value;

namespace {

constexpr const char* scene = R"({"format": "mutt.scene", "version": 1, "objects": [
    {"id": "0000000000000001", "name": "Level", "components": []},
    {"id": "0000000000000002", "name": "Player", "parent": "0000000000000001",
     "transform": {"position": [3, 4]},
     "components": [{"id": "0000000000000003", "type": "Camera", "properties": {"height": 7.5}}]},
    {"id": "0000000000000004", "name": "Door", "components": []}]})";

// The arguments of an edit of a.scene. The changes are separated by commas.
std::string edit(const std::string& changes, const std::string& path = "res://a.scene") {
    return R"({"path": ")" + path + R"(", "name": "Edit", "changes": [)" + changes + "]}";
}

std::string levelEdit(const std::string& changes) { return edit(changes, "res://scenes/level1.scene"); }

const Value& at(const Value& value, std::string_view name) {
    const Object* object = value.asObject();
    REQUIRE(object);
    const Value* found = object->find(name);
    REQUIRE(found);
    return *found;
}

}  // namespace

TEST_CASE("an edited scene is the one that the commands of the editor make") {
    const ProjectCopy byTools("good_boy");
    const ProjectCopy byEditor("good_boy");
    const std::string file = "scenes/level1.scene";
    Tools tools(byTools.folder);
    Tools other(byEditor.folder);
    REQUIRE(other.workspace.update().ok());

    REQUIRE(tools.run("edit_scene", levelEdit(R"(
        {"do": "set", "object": "Doghouse", "values": {"name": "Home", "SpriteRenderer.tint": "#FF0000",
            "transform.position": [7, 2], "SpriteRenderer.enabled": false}},
        {"do": "reset", "object": "0000000000000005", "properties": ["Tilemap.renderLayer"]},
        {"do": "move_object", "object": "Scenery", "parent": "Home"},
        {"do": "remove_object", "object": "000000000000000b"})")).ok());
    REQUIRE(tools.run("paint_tiles", R"({"scene": "res://scenes/level1.scene", "object": "Ground", "areas": [
        {"from": [1, 21], "to": [0, 20], "tile": 1}, {"from": [0, 20], "tile": 2, "flip_x": true, "rotation": 90}]})").ok());

    shepherd::Document document(other.workspace.engine());
    REQUIRE(document.open("res://" + file).ok());
    const Id64 home = *Id64::parse("0000000000000007");
    const Id64 ground = *Id64::parse("0000000000000005");
    {
        shepherd::CommandScope scope(document, "The same");
        scope.object(home).set("name", std::string("Home"));
        scope.object(home).set("SpriteRenderer.tint", Color{1, 0, 0, 1});
        scope.object(home).set("transform.position", Vec2{7, 2});
        scope.object(home).set("SpriteRenderer.enabled", false);
        scope.object(ground).reset("Tilemap.renderLayer");
        scope.object(*Id64::parse("0000000000000003")).setParent(home);
        scope.object(*Id64::parse("000000000000000b")).destroy();
        REQUIRE(scope.commit().ok());
        shepherd::CommandScope paint(document, "Paint");
        const std::array cells{dachshund::CellTile{{0, 20}, {2, {true, 90}}}, dachshund::CellTile{{1, 20}, 1},
                               dachshund::CellTile{{0, 21}, 1}, dachshund::CellTile{{1, 21}, 1}};
        paint.object(ground).setTiles(document.find(ground)->getComponent<dachshund::Tilemap>()->fileId(), cells);
        REQUIRE(paint.commit().ok());
    }
    REQUIRE(document.save().ok());

    CHECK(byTools.content().at(file) == byEditor.content().at(file));
}

TEST_CASE("values that were read can be set again without changing anything") {
    for (const char* sample : {"good_boy", "night_watch"}) {
        const ProjectCopy project(sample);
        Tools tools(project.folder);
        for (const char* type : {"Scene", "Prefab"}) {
            const auto list = tools.run("list_assets", std::string(R"({"type": ")") + type + R"("})");
            REQUIRE(list.ok());
            for (const Value& asset : *at(list->data, "assets").asArray()) {
                const std::string path = *at(asset, "path").asString();
                const auto tree = tools.run("read_scene", R"({"path": ")" + path + R"("})");
                REQUIRE(tree.ok());
                for (const Value& object : *at(tree->data, "objects").asArray()) {
                    const std::string id = *at(object, "id").asString();
                    const auto read = tools.run("read_object", R"({"path": ")" + path + R"(", "object": ")" + id + R"("})");
                    REQUIRE(read.ok());
                    Object values;
                    for (const Value& component : *at(read->data, "components").asArray()) {
                        const Value* componentId = component.asObject()->find("id");
                        const std::string name =
                            componentId ? *componentId->asString() : *at(component, "type").asString();
                        for (const char* group : {"properties", "scriptProperties"}) {
                            const Value* properties = component.asObject()->find(group);
                            if (!properties) {
                                continue;
                            }
                            for (const auto& [property, value] : *properties->asObject()) {
                                // Cells are painted, and not set.
                                if (property != "cells") {
                                    const std::string prefix =
                                        group == std::string("properties") ? "" : "scriptProperties.";
                                    values.set(name + "." + prefix + property, value);
                                }
                            }
                        }
                    }
                    const std::string changes =
                        R"({"do": "set", "object": ")" + id + R"(", "values": )" + writeLine(values).value() + "}";
                    INFO(path << " " << changes);
                    const auto edited = tools.run("edit_scene", edit(changes, path));
                    INFO((edited.ok() ? "" : edited.error().text()));
                    REQUIRE(edited.ok());
                    CHECK(at(edited->data, "changed") == Value(false));
                }
            }
        }
    }
}

TEST_CASE("a change can use what an earlier one has added") {
    const ProjectCopy project(Files{{"a.scene", scene}, {"b.lua", "local B = {}\nB.properties = {{\"friend\", Property.object()}, "
                                                            "{\"speed\", 1}}\nreturn B\n"}});
    Tools tools(project.folder);

    const std::string added = tools.text("edit_scene", edit(R"(
        {"do": "add_object", "name": "Box", "parent": "Level", "index": 0, "position": [1, 2], "components": ["Script"],
         "values": {"Script.script": "res://b.lua", "Script.properties.friend": "Player", "Script.properties.speed": 3}},
        {"do": "add_component", "object": "Level/Box", "component": "BoxCollider", "values": {"size": [2, 5]}},
        {"do": "add_object", "name": "Lid", "parent": "Level/Box"},
        {"do": "remove_component", "object": "Player", "component": "Camera"})"));

    CHECK(has(added, R"("path": "Level/Box/Lid")"));
    const std::string box = tools.text("read_object", R"({"path": "res://a.scene", "object": "Box"})");
    CHECK(has(box, R"("position": [1, 2])"));
    CHECK(has(box, R"("size": [2, 5])"));
    CHECK(has(box, R"("speed": 3)"));
    CHECK(has(box, "0000000000000002"));
    CHECK_FALSE(has(tools.text("read_object", R"({"path": "res://a.scene", "object": "Player"})"), "Camera"));
    const std::string tree = tools.text("read_scene", R"({"path": "res://a.scene"})");
    CHECK(tree.find("\"Box\"") < tree.find("\"Player\""));
}

TEST_CASE("a change with a mistake changes nothing and says why") {
    const ProjectCopy project(Files{{"a.scene", scene}, {"b.lua", "return {}"}, {"c.prefab", ""}});
    Tools tools(project.folder);
    REQUIRE(tools.run("project_info").ok());
    const auto before = project.content();

    const std::map<std::string, std::string> mistakes{
        {R"({"do": "set", "object": "Nobody", "values": {}})", "no object"},
        {R"({"do": "set", "object": "Player"})", "\"values\" is missing"},
        {R"({"do": "remove_object"})", "\"object\" is missing"},
        {R"({"do": "remove_object", "object": "Door", "prefab": "res://c.prefab"})", "\"prefab\" has no meaning"},
        {R"({"do": "set", "object": "Player", "values": {"Camera.height": "tall"}})", "Camera.height"},
        {R"({"do": "set", "object": "Player", "values": {"Camera.width": 3}})", "no property \"width\""},
        {R"({"do": "set", "object": "Player", "values": {"Sprite.tint": 3}})", "no component Sprite"},
        {R"({"do": "set", "object": "Player", "values": {"active": 3}})", "active"},
        {R"({"do": "set", "object": "Player", "values": {"transform.enabled": false}})", "enabled"},
        {R"({"do": "add_component", "object": "Player", "component": "Cat"})", "Cat"},
        {R"({"do": "add_component", "object": "Player", "component": "SpriteRenderer",
             "values": {"sprite": "res://b.lua"}})", "is a Script, and not a Texture"},
        {R"({"do": "add_component", "object": "Player", "component": "SpriteRenderer",
             "values": {"sprite": "res://gone.png"}})", "no asset res://gone.png"},
        {R"({"do": "remove_component", "object": "Player", "component": "Transform"})", "keeps its Transform"},
        {R"({"do": "add_prefab", "prefab": "res://gone.prefab"})", "no prefab"},
        {R"({"do": "move_object", "object": "Level", "parent": "Player"})", "move_object"},
    };
    for (const auto& [change, reason] : mistakes) {
        INFO(change);
        const std::string error = tools.error("edit_scene", edit(R"({"do": "add_object", "name": "New"}, )" + change));
        INFO(error);
        CHECK(has(error, "nothing was changed, because of change 2"));
        CHECK(has(error, reason));
        CHECK(project.content() == before);
    }
    CHECK(has(tools.error("edit_scene", edit(R"({"do": "jump"})")), "must be one of add_object"));
    CHECK(has(tools.error("edit_scene", edit(R"({"object": "Door"})")), "Number 1 of \"changes\""));
    CHECK(has(tools.error("edit_scene", edit("", "res://b.lua")), "neither a scene nor a prefab"));
    CHECK(has(tools.error("undo"), "nothing to undo"));
}

TEST_CASE("undoing every step restores every file, and redo makes them again") {
    const ProjectCopy project("good_boy");
    Tools tools(project.folder);
    const auto before = project.content();
    const std::string level = "res://scenes/level1.scene";
    const std::vector<std::pair<std::string, std::string>> steps{
        {"edit_scene", levelEdit(R"({"do": "add_object", "name": "Sign", "components": ["SpriteRenderer"]},
                                    {"do": "add_prefab", "prefab": "res://prefabs/bone.prefab", "parent": "Sign"})")},
        {"edit_scene", edit(R"({"do": "set", "object": "Bone", "values": {"SpriteRenderer.order": 7}})",
                            "res://prefabs/bone.prefab")},
        {"create_prefab", R"({"scene": ")" + level + R"(", "object": "Sign", "path": "res://prefabs/new/sign.prefab"})"},
        {"paint_tiles", R"({"scene": "res://scenes/level2.scene", "object": "Ground",
                            "areas": [{"from": [0, 30], "to": [9, 30], "tile": 0}]})"},
        {"write_file", R"({"path": "res://scripts/door.lua", "text": "return {}\n"})"},
        {"write_file", R"({"path": "res://scripts/door.lua", "old": "{}", "new": "{open = true}"})"},
        {"manage_asset", R"({"action": "create_folder", "path": "res://boss"})"},
        {"manage_asset", R"({"action": "create_scene", "path": "res://boss/boss.scene"})"},
        {"manage_asset", R"({"action": "move", "path": "res://scripts/door.lua", "to": "res://boss/door.lua"})"},
        {"manage_asset", R"({"action": "move", "path": "res://boss/door.lua", "to": "res://boss/gate.lua"})"},
        {"manage_asset", R"({"action": "settings", "path": "res://sounds/bone.wav", "settings": {"mode": "streamed"}})"},
        {"manage_asset", R"({"action": "delete", "path": "res://boss"})"},
    };

    std::vector<std::map<std::string, std::string>> states;
    for (const auto& [tool, arguments] : steps) {
        states.push_back(project.content());
        INFO(tool << " " << arguments);
        const auto reply = tools.run(tool, arguments);
        INFO((reply.ok() ? "" : reply.error().text()));
        REQUIRE(reply.ok());
        CHECK((project.content() != states.back() || has(arguments, "create_folder")));  // that makes no file
    }
    const auto after = project.content();
    for (std::size_t i = steps.size(); i-- > 0;) {
        INFO(steps[i].second);
        CHECK(has(tools.text("undo"), "undone"));
        CHECK(project.content() == states[i]);
    }
    CHECK(project.content() == before);
    for (std::size_t i = 0; i < steps.size(); ++i) {
        CHECK(has(tools.text("redo"), "redone"));
    }
    CHECK(project.content() == after);
    CHECK(has(tools.error("redo"), "nothing to redo"));
}

TEST_CASE("work of other programs is not overwritten") {
    const ProjectCopy project(Files{{"a.scene", scene}, {"a.lua", "return 1"}});
    Tools tools(project.folder);
    REQUIRE(tools.run("read_scene", R"({"path": "res://a.scene"})").ok());
    REQUIRE(tools.run("read_file", R"({"path": "res://a.lua"})").ok());
    const std::string others = std::string(scene).replace(std::string(scene).find("Door"), 4, "Gate");
    const std::string add = edit(R"({"do": "add_object", "name": "New"})");

    SECTION("by an edit") {
        project.write("a.scene", others);
        project.write("a.lua", "return 2");
        CHECK(has(tools.error("edit_scene", add), "changed by another program"));
        CHECK(has(tools.error("write_file", R"({"path": "res://a.lua", "text": "return 3"})"), "changed by another program"));
        CHECK(has(tools.error("manage_asset", R"({"action": "delete", "path": "res://a.lua"})"), "changed by another"));
        CHECK(project.content().at("a.scene") == others);
        CHECK(project.content().at("a.lua") == "return 2");

        REQUIRE(tools.run("read_scene", R"({"path": "res://a.scene"})").ok());
        REQUIRE(tools.run("edit_scene", add).ok());
        CHECK(has(project.content().at("a.scene"), "Gate"));
    }
    SECTION("by undo and redo") {
        REQUIRE(tools.run("edit_scene", add).ok());
        project.write("a.scene", others);
        CHECK(has(tools.error("undo"), "cannot be undone any more"));
        CHECK(project.content().at("a.scene") == others);

        REQUIRE(tools.run("write_file", R"({"path": "res://a.lua", "text": "return 3"})").ok());
        REQUIRE(tools.run("undo").ok());
        project.write("a.lua", "return 4");
        CHECK(has(tools.error("redo"), "cannot be redone any more"));
        CHECK(project.content().at("a.lua") == "return 4");
    }
    SECTION("when something new is undone") {
        REQUIRE(tools.run("write_file", R"({"path": "res://new.lua", "text": "return 1"})").ok());
        project.write("new.lua", "return 2");
        CHECK(has(tools.error("undo"), "another program has changed new.lua"));
        CHECK(project.content().at("new.lua") == "return 2");

        REQUIRE(tools.run("manage_asset", R"({"action": "create_folder", "path": "res://folder"})").ok());
        project.write("folder/work.txt", "important");
        CHECK(has(tools.error("undo"), "was put into the folder"));
        CHECK(project.content().at("folder/work.txt") == "important");
    }
}

TEST_CASE("text files are written, and their mistakes are reported") {
    const ProjectCopy project(Files{{"a.lua", "local a = 1\r\nlocal b = 1\r\nreturn a\r\n"}});
    Tools tools(project.folder);

    CHECK(has(tools.error("write_file", R"({"path": "res://a.lua", "text": "return 1"})"), "Read it before"));
    CHECK(has(tools.error("write_file", R"({"path": "res://a.lua", "old": "= 1", "new": "= 2"})"), "more than once"));
    CHECK(has(tools.error("write_file", R"({"path": "res://a.lua", "old": "c", "new": "d", "text": ""})"), "either"));
    CHECK(has(tools.error("write_file", R"({"path": "res://a.lua", "old": "zebra", "new": "d"})"), "does not contain"));
    CHECK(has(tools.error("write_file", R"({"path": "res://b.lua", "old": "a", "new": "d"})"), "does not exist"));
    CHECK_FALSE(project.content().contains("b.lua"));

    // The line ends of the file stay as they are.
    const std::string replaced =
        tools.text("write_file", R"({"path": "res://a.lua", "old": "local b = 1\nreturn a", "new": "return\na +"})");
    CHECK(has(replaced, R"("problem": "res://a.lua:4:)"));
    CHECK(project.content().at("a.lua") == "local a = 1\r\nreturn\r\na +\r\n");
    CHECK_FALSE(has(tools.text("write_file", R"({"path": "res://a.lua", "old": "a +", "new": "a"})"), "problem"));

    // Settings with a mistake would stop the project from opening.
    REQUIRE(tools.run("read_file", R"({"path": "res://project.mutt"})").ok());
    const std::string settings = project.content().at("project.mutt");
    CHECK_FALSE(tools.run("write_file", R"({"path": "res://project.mutt", "text": "{"})").ok());
    CHECK(project.content().at("project.mutt") == settings);
}

TEST_CASE("only files of the game can be changed") {
    const ProjectCopy project(Files{{"a.scene", scene}, {"a.lua", "return 1"}, {".git/config", "secret"}});
    const ProjectCopy other(Files{{"secret.lua", "return 2"}});
    Tools tools(project.folder);
    REQUIRE(tools.run("project_info").ok());
    const auto before = project.content();
    const auto beforeOther = other.content();
    const auto refused = [&](const std::string& path) {
        INFO(path);
        CHECK_FALSE(tools.run("write_file", R"({"path": ")" + path + R"(", "text": "x"})").ok());
        for (const char* action : {"create_folder", "create_scene", "delete"}) {
            CHECK_FALSE(tools.run("manage_asset",
                                  std::format(R"({{"action": "{}", "path": "{}"}})", action, path)).ok());
        }
        CHECK_FALSE(tools.run("manage_asset",
                              std::format(R"({{"action": "move", "path": "res://a.lua", "to": "{}"}})", path)).ok());
        CHECK_FALSE(tools.run("create_prefab",
                              std::format(R"({{"scene": "res://a.scene", "object": "Door", "path": "{}"}})", path)).ok());
    };
    for (const char* path : {"res://../x.lua", "C:/x.lua", "/x.lua", "user://x.lua", "engine://x.lua", "res://.git/config",
                             "res://.mutt-cache/x.lua", "res://a.lua.meta", "res://"}) {
        refused(path);
    }
    for (const char* path : {"res://x.exe", "res://x.bat", "res://x.sh", "res://x.png", "res://x", "res://a.scene",
                             "res://a.lua.meta", "res://CMakeLists.txt", "res://cmake/cmakelists.TXT",
                             "res://CMakePresets.json", "res://package.json"}) {
        INFO(path);
        CHECK_FALSE(tools.run("write_file", R"({"path": ")" + std::string(path) + R"(", "text": "x"})").ok());
    }
    CHECK(has(tools.error("manage_asset", R"({"action": "move", "path": "res://a.lua", "to": "res://package.json"})"),
              "what to run"));
    CHECK(project.content() == before);

    // Behind a link, not even a .meta file is created.
    std::error_code failed;
    std::filesystem::create_directory_symlink(other.folder, project.folder + "/link", failed);
    if (failed) {
        SKIP("this user may not create links");
    }
    refused("res://link/secret.lua");
    refused("res://link/new.lua");
    CHECK(other.content() == beforeOther);
}

TEST_CASE("a prefab keeps its topmost object") {
    const ProjectCopy project("good_boy");
    Tools tools(project.folder);
    const std::string path = "res://prefabs/bone.prefab";
    CHECK(has(tools.error("edit_scene", edit(R"({"do": "remove_object", "object": "Bone"})", path)), "topmost"));
    const std::string added = tools.text("edit_scene", edit(R"({"do": "add_object", "name": "Shine"})", path));
    CHECK(has(added, R"("path": "Bone/Shine")"));
    CHECK(has(tools.error("edit_scene", edit(R"({"do": "add_prefab", "prefab": "res://prefabs/bone.prefab"})", path)),
              "nothing was changed"));
}

TEST_CASE("too many tiles at once and parts of cells are refused") {
    const ProjectCopy project("good_boy");
    Tools tools(project.folder);
    const auto paint = [&](const std::string& area) {
        return tools.error("paint_tiles",
                           R"({"scene": "res://scenes/level1.scene", "object": "Ground", "areas": [)" + area + "]}");
    };
    CHECK(has(paint(R"({"from": [0, 0], "to": [1000, 1000], "tile": 0})"), "at most"));
    CHECK(has(paint(R"({"from": [-900000, -900000], "to": [900000, 900000], "tile": 0})"), "at most"));
    CHECK(has(paint(R"({"from": [0.5, 0], "tile": 0})"), "whole numbers"));
    CHECK(has(paint(R"({"from": [1e30, 0], "tile": 0})"), "whole numbers"));
    CHECK(has(paint(R"({"from": [0, 0], "tile": 0, "rotation": 45})"), "rotation"));
    CHECK_FALSE(paint(R"({"from": [0, 0], "tile": 100000})").empty());
    CHECK_FALSE(paint(R"({"from": [0, 0], "tile": 4294967296})").empty());
}
