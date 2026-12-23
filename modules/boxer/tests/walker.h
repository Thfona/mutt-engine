#pragma once

#include <cmath>
#include <memory>
#include <vector>

#include "physics_fixture.h"

namespace mutt::boxer::test {

// Walks at a constant speed under its own gravity, as a typical script does.
struct Walker {
    CharacterController& controller;
    Script& script;
    float speed = 0.0f;
    Vec2 velocity{};
    MoveResult last{};
    float slowest = 1e9f;
    float highest = -1e9f;

    static Walker& create(Physics& physics, Vec2 position, std::vector<std::unique_ptr<Walker>>& owner) {
        GameObject& object = physics.object("Player", position);
        auto* controller = object.addComponent<CharacterController>();
        Script& script = physics.script(object);
        owner.push_back(std::make_unique<Walker>(*controller, script));
        Walker& walker = *owner.back();
        script.fixedUpdate = [&walker](float dt) {
            const Vec2 before = positionOf(walker.controller);
            walker.velocity.x = walker.speed;
            walker.velocity.y -= 40.0f * dt;
            walker.last = walker.controller.move(walker.velocity, dt);
            walker.velocity = walker.last.velocity;
            const Vec2 after = positionOf(walker.controller);
            walker.slowest = std::min(walker.slowest, std::abs(after.x - before.x) / dt);
            walker.highest = std::max(walker.highest, after.y);
        };
        return walker;
    }
    void forget() {
        slowest = 1e9f;
        highest = -1e9f;
    }
};

struct Level : Physics {
    std::vector<std::unique_ptr<Walker>> walkers;
    using Physics::Physics;
    Walker& walker(Vec2 position) { return Walker::create(*this, position, walkers); }
};

}  // namespace mutt::boxer::test
