#include <catch2/catch_test_macros.hpp>
#include <format>
#include <initializer_list>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "level_runner.h"
#include "mutt/dachshund/tilemap.h"
#include "project_copy.h"
#include "tool_runner.h"

using namespace mutt;
using namespace mutt::kelpie;
using namespace mutt::kelpie::test;
using collie::Object;
using collie::Value;

namespace {

Object with(std::initializer_list<Object::Entry> entries) {
    Object object;
    for (const auto& [name, value] : entries) {
        object.set(name, value);
    }
    return object;
}

constexpr const char* level = "res://scenes/level1.scene";

// Calls a tool with arguments that must be right.
void call(Tools& tools, const std::string& tool, const Object& arguments) {
    const std::string text = writeLine(arguments).value();
    INFO(tool << " " << text);
    const auto reply = tools.run(tool, text);
    INFO((reply ? "" : reply.error().text()));
    REQUIRE(reply.ok());
}

void edit(Tools& tools, const std::string& path, const std::string& name, const std::string& changes) {
    const auto list = collie::parse("[" + changes + "]");
    INFO(changes);
    REQUIRE(list.ok());
    Object arguments;
    arguments.set("path", path);
    arguments.set("name", name);
    arguments.set("changes", *list);
    call(tools, "edit_scene", arguments);
}

// The tiles of an object in the sample.
Value cellsOf(Tools& tools, const std::string& object) {
    const auto reply = tools.run("read_object", std::format(R"({{"path": "{}", "object": "{}"}})", level, object));
    REQUIRE(reply.ok());
    return at(component(reply->data, "Tilemap"), "cells");
}

// The same tiles as rectangles, each one row high.
collie::Array areasOf(const Value& cells) {
    dachshund::Tilemap map;
    REQUIRE(map.setCells(std::make_shared<const Value>(cells)).ok());
    collie::Array areas;
    for (int y = 0; y < 32; ++y) {
        for (int x = 0; x < 96;) {
            const int first = x;
            const int tile = map.getTile(x, y);
            while (x < 96 && map.getTile(x, y) == tile) {
                ++x;
            }
            if (tile >= 0) {
                Object area;
                area.set("from", collie::Array{first, y});
                area.set("to", collie::Array{x - 1, y});
                area.set("tile", tile);
                areas.emplace_back(std::move(area));
            }
        }
    }
    return areas;
}

}  // namespace

// The exit test of M4 (docs/specs/mutt.md §8.5).
TEST_CASE("the first level of the M0 sample is built with the tools alone, and played to the end") {
    const ProjectCopy sample("platformer");
    Tools original(sample.folder, {.readOnly = true});
    // An empty project. Tools cannot draw, so the images are there already.
    const ProjectCopy project(Files{});
    REQUIRE(project.files.copy(sample.folder + "/art", project.folder + "/art").ok());
    Tools tools(project.folder);

    for (const auto& [name, text] : sample.content()) {
        if (name == "project.mutt" || name.ends_with(".lua") || name.ends_with(".anim") || name.ends_with(".tileset")) {
            Object file;
            file.set("path", "res://" + name);
            file.set("text", text);
            if (name == "project.mutt") {
                REQUIRE(tools.run("read_file", R"({"path": "res://project.mutt"})").ok());
            }
            call(tools, "write_file", file);
        }
    }
    for (const std::string path : {"res://scenes/home.scene", level}) {
        call(tools, "manage_asset", with({{"action", "create_scene"}, {"path", path}}));
    }
    edit(tools, level, "Add the level", R"(
        {"do": "add_object", "name": "Level", "components": ["Script"]},
        {"do": "set", "object": "Level", "values": {"Script.script": "res://scripts/level.lua"}},
        {"do": "add_object", "name": "Scenery", "position": [0, 0]},
        {"do": "add_component", "object": "Scenery", "component": "Tilemap",
         "values": {"tileset": "res://tiles.tileset", "renderLayer": "background"}},
        {"do": "add_object", "name": "Ground", "position": [0, 0]},
        {"do": "add_component", "object": "Ground", "component": "Tilemap", "values": {"tileset": "res://tiles.tileset"}},
        {"do": "add_object", "name": "Doghouse", "position": [84.5, 4],
         "components": ["SpriteRenderer", "BoxCollider", "Script"]},
        {"do": "set", "object": "Doghouse", "values": {"SpriteRenderer.sprite": "res://art/house.png",
         "SpriteRenderer.layer": "background", "BoxCollider.layer": "pickup", "BoxCollider.size": [0.6, 1],
         "BoxCollider.offset": [0, -0.5], "BoxCollider.isTrigger": true, "Script.script": "res://scripts/goal.lua"}},
        {"do": "add_object", "name": "Player", "position": [2.5, 3.5],
         "components": ["SpriteRenderer", "Animator", "CharacterController", "Script"]},
        {"do": "set", "object": "Player", "values": {"SpriteRenderer.order": 1,
         "Animator.clip": "res://animations/idle.anim", "CharacterController.layer": "player",
         "CharacterController.size": [0.7, 0.9], "CharacterController.offset": [0, -0.05],
         "Script.script": "res://scripts/player.lua"}},
        {"do": "set", "object": "Camera", "values": {"Camera.height": 11, "Camera.background": "#7EC8E3FF",
         "Camera.follow": "Player", "Camera.followOffset": [0, 2]}},
        {"do": "add_object", "name": "Coin", "position": [15.5, 5.5],
         "components": ["SpriteRenderer", "Animator", "CircleCollider", "Script"]},
        {"do": "set", "object": "Coin", "values": {"Animator.clip": "res://animations/coin.anim",
         "CircleCollider.layer": "pickup", "CircleCollider.radius": 0.35, "CircleCollider.isTrigger": true,
         "Script.script": "res://scripts/coin.lua"}})");
    call(tools, "create_prefab", with({{"scene", level}, {"object", "Coin"}, {"path", "res://prefabs/coin.prefab"}}));
    edit(tools, level, "Add coins", R"(
        {"do": "add_prefab", "prefab": "res://prefabs/coin.prefab", "position": [21.5, 7.5]},
        {"do": "add_prefab", "prefab": "res://prefabs/coin.prefab", "position": [30.5, 4.5]})");
    for (const char* object : {"Scenery", "Ground"}) {
        call(tools, "paint_tiles", with({{"scene", level}, {"object", object}, {"areas", areasOf(cellsOf(original, object))}}));
        CHECK(cellsOf(tools, object) == cellsOf(original, object));
    }
    CHECK(has(tools.text("check_project"), R"("broken": 0)"));

    CHECK(has(tools.text("start_game"), "There are 3 coins on the way"));
    const std::string answers = LevelRunner(tools, level).play();

    REQUIRE_FALSE(answers.empty());
    CHECK(has(answers, "home with "));
    CHECK(has(answers, "res://scenes/home.scene"));
    CHECK_FALSE(has(answers, "Logged meanwhile"));
}
