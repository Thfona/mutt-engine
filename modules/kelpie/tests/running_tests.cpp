#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <format>
#include <string>
#include <vector>

#include "level_runner.h"
#include "project_copy.h"
#include "tool_runner.h"

using namespace mutt;
using namespace mutt::kelpie;
using namespace mutt::kelpie::test;
using collie::Array;
using collie::Object;
using collie::Value;

namespace {

// A game with one script on one object.
Files gameWith(const std::string& script) {
    return {{"project.mutt", R"({"format": "mutt.project", "version": 1, "name": "Test", "startScene": "res://a.scene",
                "sections": {"input": {"actions": {"Space": {"type": "button", "bindings": ["key:Space"]},
                "A": {"type": "button", "bindings": ["key:A"]}, "Click": {"type": "button", "bindings": ["mouse:Left"]}}}}})"},
            {"a.lua", script},
            {"a.scene", R"({"format": "mutt.scene", "version": 1, "objects": [
                {"id": "0000000000000001", "name": "Thing", "components": [{"id": "0000000000000002", "type": "Script",
                 "properties": {"script": {"path": "res://a.lua"}}}]}]})"}};
}

std::string play(const std::string& steps, const std::string& game = "game1") {
    return R"({"game": ")" + game + R"(", "steps": [)" + steps + "]}";
}

}  // namespace

TEST_CASE("a level is finished with the tools alone, twice with the same result") {
    const ProjectCopy project("good_boy");
    std::vector<std::string> runs;
    for (int run = 0; run < 2; ++run) {
        Tools tools(project.folder);
        const auto started = tools.run("start_game", R"({"scene": "res://scenes/level1.scene"})");
        REQUIRE(started.ok());
        CHECK(at(started->data, "width") == Value(1280));
        runs.push_back(LevelRunner(tools, "res://scenes/level1.scene").play());
        REQUIRE_FALSE(runs.back().empty());
        CHECK_FALSE(has(runs.back(), "Logged meanwhile"));
        CHECK(has(runs.back(), "res://scenes/level2.scene"));
    }
    CHECK(runs[0] == runs[1]);
}

TEST_CASE("a game goes on by the frames and input that it gets") {
    const ProjectCopy project(gameWith(R"(
        local A = {}
        A.properties = { { "frames", 0 } }
        function A:OnUpdate()
            self.frames = self.frames + 1
            for _, key in ipairs({ "Space", "A" }) do
                if Input.wasPressed(key) then print(key .. " in " .. self.frames) end
            end
            if Input.wasPressed("Click") then
                local at = Input.mousePosition()
                print("click at " .. at.x .. " " .. at.y)
            end
            if self.frames == 50 then Game.quit() end
        end
        return A)"));
    Tools tools(project.folder);
    CHECK(has(tools.error("play_game", play("")), "no game runs"));

    const std::string started = tools.text("start_game", R"({"width": 640, "height": 360})");
    CHECK(has(started, R"("game": "game1")"));
    CHECK(has(started, R"("frame": 1)"));
    CHECK(has(started, R"("width": 640)"));

    const std::string played = tools.text("play_game", play(R"({"press": ["key:Space"], "frames": 10},
        {"release": ["key:Space"], "press": ["key:A"], "frames": 5}, {})"));
    CHECK(has(played, R"("framesRun": 16)"));
    INFO(played);
    CHECK(has(played, "Space in 2"));
    CHECK(has(played, "A in 12"));
    CHECK(has(played, R"("held": ["key:A"])"));
    CHECK(has(tools.text("read_object", R"({"game": "game1", "object": "Thing"})"), R"("frames": 17)"));
    CHECK(has(tools.text("read_scene", R"({"game": "game1"})"), R"("name": "Thing")"));
    // The file is not involved.
    CHECK(has(tools.text("read_object", R"({"path": "res://a.scene", "object": "Thing"})"), R"("frames": 0)"));

    const std::string clicked = tools.text("play_game", play(R"({"pointer": [30, 40], "press": ["mouse:Left"]})"));
    CHECK(has(clicked, "click at 30"));

    // A second gamepad, and the wheel, which cannot be held.
    CHECK(has(tools.text("play_game", play(R"({"press": ["pad2:South", "mouse:WheelUp"]}, {"release": ["pad2:South"]})")),
              R"("held": ["key:A", "mouse:Left"])"));
    CHECK(has(tools.error("play_game", play(R"({"press": ["pad9:South"]})")), "no input \"pad9:South\""));

    // Nothing runs if one of the steps is wrong.
    CHECK(has(tools.error("play_game", play(R"({"frames": 5}, {"press": ["key:Cat"]})")), "no input \"key:Cat\""));
    CHECK(has(tools.error("play_game", play(R"({"frames": 3000}, {"frames": 601})")), "at most 3600 frames"));
    CHECK(has(tools.error("play_game", play(R"({"frames": 0})")), "from 1 to 3600"));
    CHECK(has(tools.text("play_game", play("")), R"("frame": 20)"));
    CHECK(has(tools.text("play_game", play(R"({"text": "Rex"})")), "went nowhere"));

    const std::string end = tools.text("play_game", play(R"({"frames": 100})"));
    CHECK(has(end, R"("ended": true)"));
    CHECK(has(end, R"("frame": 50)"));
    CHECK(has(tools.error("play_game", play(R"({"frames": 1})")), "ended itself"));
    CHECK(tools.run("read_scene", R"({"game": "game1"})").ok());

    CHECK(has(tools.text("start_game"), R"("game": "game2")"));
    CHECK(has(tools.error("play_game", play("")), "game2 does"));
    CHECK(tools.run("stop_game", R"({"game": "game2"})").ok());
    CHECK(has(tools.error("read_scene", R"({"game": "game2"})"), "no game runs"));
    CHECK(has(tools.error("read_scene"), "either"));
}

TEST_CASE("text is typed into the field that has the focus") {
    const ProjectCopy project("night_watch");
    Tools tools(project.folder);
    REQUIRE(tools.run("start_game").ok());
    bool hasFocus = false;
    for (int i = 0; i < 6 && !hasFocus; ++i) {
        hasFocus = has(tools.text("play_game", play(R"({"press": ["key:Up"], "frames": 2},
            {"release": ["key:Up"], "frames": 2})")), "/Name\"");
    }
    REQUIRE(hasFocus);

    const std::string typed = tools.text("play_game", play(R"({"press": ["key:Enter"], "frames": 2},
        {"release": ["key:Enter"], "frames": 2}, {"text": "Rex", "frames": 2})"));

    CHECK_FALSE(has(typed, "went nowhere"));
    CHECK(has(tools.text("read_object", R"({"game": "game1", "object": "Name"})"), R"("text": "Rex")"));
}

TEST_CASE("saves of a game are its own, and are kept if that is wanted") {
    const ProjectCopy project(gameWith(R"(
        return { OnStart = function()
            local data = Save.read("score")
            print("score " .. (data and data.value or 0))
            Save.write("score", { value = 7 })
        end })"));
    Tools tools(project.folder);
    REQUIRE(tools.run("project_info").ok());
    const Files before = project.content();

    CHECK(has(tools.text("start_game"), "score 0"));
    CHECK(has(tools.text("start_game"), "score 0"));
    CHECK(has(tools.text("start_game", R"({"keep_saves": true})"), "score 7"));
    CHECK(project.content() == before);
}

TEST_CASE("a script that does not end is stopped, and the next request works") {
    const ProjectCopy project(gameWith("return { OnUpdate = function() while true do end end }"));
    Tools tools(project.folder, {.scriptTimeLimit = std::chrono::milliseconds(30)});
    CHECK(has(tools.text("start_game"), "stopped, because it ran for longer"));
    CHECK(tools.run("read_scene", R"({"game": "game1"})").ok());

    // One that does so before it returns its class also stops the tools that edit.
    project.write("a.lua", "while true do end");
    CHECK(has(tools.text("read_scene", R"({"path": "res://a.scene"})"), "stopped, because it ran for longer"));
    CHECK(tools.run("project_info").ok());
}

TEST_CASE("a game that is too slow does not keep the assistant waiting") {
    const ProjectCopy project(gameWith("return {}"));
    Tools tools(project.folder, {.patience = std::chrono::milliseconds(0)});
    REQUIRE(tools.run("start_game").ok());
    const std::string played = tools.text("play_game", play(R"({"frames": 1000}, {"press": ["key:A"], "frames": 5})"));
    CHECK(has(played, "took too long"));
    CHECK_FALSE(has(played, "key:A"));
    CHECK(tools.run("play_game", play("{}")).ok());
}

TEST_CASE("the running game takes over changed scripts, and what is edited does not disturb it") {
    const ProjectCopy project(gameWith("return { OnUpdate = function() print('old') end }"));
    Tools tools(project.folder);
    CHECK(has(tools.text("start_game"), "old"));
    REQUIRE(tools.run("write_file", R"({"path": "res://a.lua", "old": "old", "new": "new"})").ok());
    REQUIRE(tools.run("edit_scene", R"({"path": "res://a.scene", "name": "Rename", "changes": [
        {"do": "set", "object": "Thing", "values": {"name": "Other"}}]})").ok());
    CHECK(has(tools.text("play_game", play("{}")), "new"));
    CHECK(has(tools.text("read_scene", R"({"game": "game1"})"), "Thing"));
}

TEST_CASE("mistakes in a project are found without running it") {
    const ProjectCopy project(gameWith("return {}"));
    Tools tools(project.folder);
    CHECK(has(tools.text("check_project"), R"("broken": 0)"));
    project.write("b.lua", "return (");
    project.write("c.tileset", "{");
    const std::string found = tools.text("check_project");
    CHECK(has(found, R"("broken": 2)"));
    CHECK(has(found, "res://b.lua:1"));
    CHECK(has(found, "res://c.tileset"));
}

TEST_CASE("mistakes in what a script declares are found") {
    const ProjectCopy project(gameWith("return {}"));
    Tools tools(project.folder);
    const char* const door = R"({"path": "res://door.lua",
        "text": "return { properties = { speed = 2 }, OnUpdate = function() end }"})";
    CHECK(has(tools.text("write_file", door), "res://door.lua: properties must be a list"));
    CHECK(has(tools.text("check_project"), R"("broken": 1)"));
}

TEST_CASE("games run in a project that may only be read") {
    const ProjectCopy project("night_watch");
    const Files before = project.content();
    Tools tools(project.folder, {.readOnly = true});
    CHECK(tools.run("start_game").ok());
    CHECK(tools.run("play_game", play(R"({"frames": 30})")).ok());
    CHECK(tools.run("check_project").ok());
    CHECK(project.content() == before);
}
