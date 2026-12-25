#pragma once

#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <format>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <utility>

#include "mutt/collie/value.h"
#include "mutt/dachshund/tilemap.h"
#include "tool_runner.h"

namespace mutt::kelpie::test {

inline const collie::Value& at(const collie::Value& value, std::string_view name) {
    const collie::Object* object = value.asObject();
    REQUIRE(object);
    const collie::Value* found = object->find(name);
    REQUIRE(found);
    return *found;
}

inline Vec2 pointOf(const collie::Value& value) {
    const collie::Array& list = *value.asArray();
    return {static_cast<float>(list[0].number()), static_cast<float>(list[1].number())};
}

// A component of what read_object returned.
inline const collie::Value& component(const collie::Value& object, std::string_view type) {
    for (const collie::Value& entry : *at(object, "components").asArray()) {
        if (*at(entry, "type").asString() == type) {
            return at(entry, "properties");
        }
    }
    FAIL("the component is missing");
    return object;
}

// Finishes the first level of a sample with nothing but the tools: runs to the right, and jumps over whatever is in the
// way.
class LevelRunner {
public:
    LevelRunner(Tools& tools, std::string scene) : tools_(tools), scene_(std::move(scene)) {
        const collie::Value ground = read("Ground");
        origin_ = pointOf(at(ground, "worldPosition"));
        REQUIRE(map_.setCells(std::make_shared<const collie::Value>(at(component(ground, "Tilemap"), "cells"))).ok());
    }

    // Returns every answer in one text. Empty if two minutes of the game were not enough.
    std::string play() {
        std::string answers;
        for (int frame = 0; frame < 120 * 60; frame += 3) {
            decide();
            const auto reply = tools_.run("play_game", std::format(R"({{"game": "game1", "steps": [{{{}"frames": 3}}]}})",
                                                                   change_));
            REQUIRE(reply.ok());
            change_.clear();
            answers += writeLine(reply->data).value() + reply->text;
            if (at(reply->data, "scenes") != collie::Value(collie::Array{scene_})) {
                return answers;
            }
            answers += writeLine(at(read("Player"), "worldPosition")).value();
        }
        return {};
    }

private:
    static constexpr int spikes = 7;

    collie::Value read(const std::string& object) {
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
        const collie::Value player = read("Player");
        const Vec2 position = pointOf(at(player, "worldPosition"));
        const float speed = position.y - last_.y;
        last_ = position;
        const Vec2 cell = position - Vec2(0, 0.3f) - origin_;
        const int x = static_cast<int>(std::floor(cell.x));
        const int feet = static_cast<int>(std::floor(cell.y));
        if (at(component(player, "CharacterController"), "grounded") != collie::Value(true)) {
            // Stops in the air above the last safe place.
            hold("key:D", !(speed < 0 && canStand(x, feet - 5, feet) && !canStand(x + 1, feet - 5, feet)));
            return;
        }
        if (held_.contains("key:Space")) {
            // A second jump needs the key to be let go in between.
            hold("key:Space", false);
            hold("key:D", false);
            return;
        }
        if (canStand(x, feet - 1, feet + 1) && canStand(x + 1, feet - 1, feet + 1) && !isWall(x + 1, feet)) {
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
    std::string scene_;
    dachshund::Tilemap map_;
    Vec2 origin_{};
    Vec2 last_{};
    std::set<std::string> held_;
    std::string change_;
};

}  // namespace mutt::kelpie::test
