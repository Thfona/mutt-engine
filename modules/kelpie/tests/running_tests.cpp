#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cmath>
#include <format>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "mutt/dachshund/tilemap.h"
#include "project_copy.h"
#include "tool_runner.h"

using namespace mutt;
using namespace mutt::kelpie;
using namespace mutt::kelpie::test;
using collie::Array;
using collie::Object;
using collie::Value;

namespace {

const Value& at(const Value& value, std::string_view name) {
    const Object* object = value.asObject();
    REQUIRE(object);
    const Value* found = object->find(name);
    REQUIRE(found);
    return *found;
}

Vec2 pointOf(const Value& value) {
    const Array& list = *value.asArray();
    return {static_cast<float>(list[0].number()), static_cast<float>(list[1].number())};
}

// A component of what read_object returned.
const Value& component(const Value& object, std::string_view type) {
    for (const Value& entry : *at(object, "components").asArray()) {
        if (*at(entry, "type").asString() == type) {
            return at(entry, "properties");
        }
    }
    FAIL("the component is missing");
    return object;
}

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

// Finishes a level of Good Boy with nothing but the tools: runs to the right, and jumps over whatever is in the way.
class Runner {
public:
    explicit Runner(Tools& tools) : tools_(tools) {
        const Value ground = read("Ground");
        origin_ = pointOf(at(ground, "worldPosition"));
        REQUIRE(map_.setCells(std::make_shared<const Value>(at(component(ground, "Tilemap"), "cells"))).ok());
    }

    // Returns every answer in one text. Empty if two minutes of the game were not enough.
    std::string play() {
        std::string answers;
        for (int frame = 0; frame < 120 * 60; ++frame) {
            decide();
            const auto reply = tools_.run("play_game", std::format(R"({{"game": "game1", "steps": [{{{}"frames": 1}}]}})",
                                                                   change_));
            REQUIRE(reply.ok());
            change_.clear();
            answers += writeLine(reply->data).value() + reply->text;
            if (at(reply->data, "scenes") != Value(Array{"res://scenes/level1.scene"})) {
                return answers;
            }
            answers += writeLine(at(read("Player"), "worldPosition")).value();
        }
        return {};
    }

private:
    static constexpr int spikes = 7;

    Value read(const std::string& object) {
        const auto reply = tools_.run("read_object", R"({"game": "game1", "object": ")" + object + R"("})");
        REQUIRE(reply.ok());
        return reply->data;
    }
    int tile(int x, int y) const { return map_.getTile(x, y); }
    bool isGround(int x, int y) const { return tile(x, y) >= 0 && tile(x, y) != spikes; }
    bool isWall(int x, int y) const { return tile(x, y) >= 0 && tile(x, y) < 4; }
    bool canStand(int x, int lowest, int highest) const {
        for (int y = highest; y >= lowest; --y) {
            if (isGround(x, y - 1) && tile(x, y) != spikes && !isWall(x, y)) {
                return true;
            }
        }
        return false;
    }

    void decide() {
        const Value player = read("Player");
        const Vec2 position = pointOf(at(player, "worldPosition"));
        const float speed = position.y - last_.y;
        last_ = position;
        const Vec2 cell = position - Vec2(0, 0.3f) - origin_;
        const int x = static_cast<int>(std::floor(cell.x));
        const int feet = static_cast<int>(std::floor(cell.y));
        if (at(component(player, "CharacterController"), "grounded") != Value(true)) {
            // Stops in the air above the last safe place.
            hold("key:D", !(speed < 0 && canStand(x, feet - 5, feet) && !canStand(x + 1, feet - 5, feet)));
            return;
        }
        hold("key:Space", false);
        if (canStand(x, feet - 1, feet + 1) && canStand(x + 1, feet - 1, feet + 1)) {
            hold("key:D", true);
            return;
        }
        bool reachable = false;
        for (int column = x + 1; column <= x + 4; ++column) {
            reachable = reachable || canStand(column, feet - 3, feet + 2);
        }
        hold("key:D", reachable);
        hold("key:Space", reachable);
    }
    void hold(const std::string& input, bool wanted) {
        if (held_.contains(input) != wanted) {
            wanted ? static_cast<void>(held_.insert(input)) : static_cast<void>(held_.erase(input));
        }
        std::string press;
        std::string release;
        for (const char* key : {"key:D", "key:Space"}) {
            std::string& list = held_.contains(key) ? press : release;
            list += (list.empty() ? "\"" : ", \"") + std::string(key) + "\"";
        }
        change_ = R"("press": [)" + press + R"(], "release": [)" + release + "], ";
    }

    Tools& tools_;
    dachshund::Tilemap map_;
    Vec2 origin_{};
    Vec2 last_{};
    std::set<std::string> held_;
    std::string change_;
};

}  // namespace

TEST_CASE("a level is finished with the tools alone, twice with the same result") {
    const ProjectCopy project("good_boy");
    std::vector<std::string> runs;
    for (int run = 0; run < 2; ++run) {
        Tools tools(project.folder);
        const auto started = tools.run("start_game", R"({"scene": "res://scenes/level1.scene"})");
        REQUIRE(started.ok());
        CHECK(at(started->data, "width") == Value(1280));
        runs.push_back(Runner(tools).play());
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

    // Nothing runs if one of the steps is wrong.
    CHECK(has(tools.error("play_game", play(R"({"frames": 5}, {"press": ["key:Cat"]})")), "no input \"key:Cat\""));
    CHECK(has(tools.error("play_game", play(R"({"frames": 3000}, {"frames": 601})")), "at most 3600 frames"));
    CHECK(has(tools.error("play_game", play(R"({"frames": 0})")), "from 1 to 3600"));
    CHECK(has(tools.text("play_game", play("")), R"("frame": 18)"));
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

TEST_CASE("games run in a project that may only be read") {
    const ProjectCopy project("night_watch");
    const Files before = project.content();
    Tools tools(project.folder, {.readOnly = true});
    CHECK(tools.run("start_game").ok());
    CHECK(tools.run("play_game", play(R"({"frames": 30})")).ok());
    CHECK(tools.run("check_project").ok());
    CHECK(project.content() == before);
}
