#include <cmath>

#include "walker.h"

using namespace mutt;
using namespace mutt::boxer;
using namespace mutt::boxer::test;
using Lines = std::vector<std::string>;

// Slopes, one-way platforms, and moving platforms. See docs/specs/boxer.md §7.2 to §7.4.

namespace {

constexpr float standing = 0.9f;  // the centre of a character above the ground

GameObject& oneWay(Physics& physics, const std::string& name, Vec2 position, Vec2 size = {4, 0.25f}) {
    GameObject& platform = physics.box(name, position, size);
    platform.getComponent<BoxCollider>()->setOneWay(true);
    return platform;
}

// A kinematic body that a function of time moves.
GameObject& moving(Physics& physics, GameObject& platform, std::function<corgi::Transform::Pose(float)> pose) {
    platform.addComponent<Rigidbody>()->setBodyType(BodyType::Kinematic);
    auto time = std::make_shared<float>(0.0f);
    physics.script(platform, [&platform, time, pose = std::move(pose)](float dt) {
        *time += dt;
        const corgi::Transform::Pose now = pose(*time);
        platform.transform().setPosition(now.position);
        platform.transform().setRotation(now.rotation);
    });
    return platform;
}

}  // namespace

// --- Slopes ------------------------------------------------------------------------------------------------------

TEST_CASE("a character walks over a hill at constant speed without losing the ground") {
    Level level;
    const float angle = GENERATE(10.0f, 30.0f, 45.0f);
    const float speed = GENERATE(-3.0f, 3.0f, 8.0f, -8.0f);
    const float height = 10.0f * std::tan(toRadians(angle));
    // Flat, up, flat, down, and flat, as one outline.
    level.object("Hill").addComponent<Outline>()->set(
        {{{-40, -1}, {40, -1}, {40, 0}, {15, 0}, {5, height}, {-5, height}, {-15, 0}, {-40, 0}}});
    Walker& player = level.walker({speed > 0 ? -20.0f : 20.0f, 0.95f});
    level.step(10);
    player.speed = speed;
    float highest = 0.0f;
    for (int i = 0; i < static_cast<int>((20.0f + 20.0f / std::cos(toRadians(angle))) / std::abs(speed) * 60.0f); ++i) {
        const Vec2 before = positionOf(player.controller);
        level.step(1);
        const float moved = distance(before, positionOf(player.controller)) / Physics::dt;
        INFO("at " << before.x << ", " << before.y << " with " << moved);
        CHECK(player.controller.grounded());
        CHECK(player.last.velocity.x == Approx(speed));
        CHECK(player.last.velocity.y == 0.0f);
        // At a bend, the character turns within a step.
        const float place = std::abs(before.x);
        const bool isAtBend = std::abs(place - 5.0f) < 0.6f || std::abs(place - 15.0f) < 0.6f;
        CHECK(moved == Approx(std::abs(speed)).epsilon(isAtBend ? 0.6 : 0.001));
        highest = std::max(highest, positionOf(player.controller).y);
    }
    CHECK(highest > height + 0.85f);
    CHECK(std::abs(positionOf(player.controller).x) > 15.0f);
}

TEST_CASE("a character stands still on a slope, and slides down a steeper one") {
    Level level;
    GameObject& slope = level.box("Slope", {0, 0}, {60, 1});
    const float angle = GENERATE(-49.0f, 20.0f, 49.0f, 55.0f, 70.0f);
    slope.transform().setRotation(angle);
    Walker& player = level.walker({0, 3});
    level.step(60);
    const Vec2 before = positionOf(player.controller);
    level.step(60);
    const Vec2 after = positionOf(player.controller);
    if (std::abs(angle) < 50.0f) {
        CHECK(player.last.grounded);
        CHECK(distance(before, after) < 1e-3f);
    } else {
        CHECK_FALSE(player.last.grounded);
        CHECK(after.y < before.y - 1.0f);
    }
}

TEST_CASE("a character on the ground does not climb a slope that is too steep") {
    Level level;
    level.object("Ground").addComponent<Outline>()->set({{{-20, -1}, {20, -1}, {20, 20}, {10, 20}, {0, 0}, {-20, 0}}});
    Walker& player = level.walker({-3, 0.95f});
    player.speed = 8;
    level.step(120);
    CHECK(player.controller.grounded());
    CHECK(player.last.hitWall);
    CHECK(player.last.velocity.x == Approx(0.0f).margin(1e-3));
    CHECK(positionOf(player.controller).y == Approx(standing).margin(0.01));
}

TEST_CASE("a character jumps from a slope") {
    Level level;
    level.box("Slope", {0, 0}, {60, 1}).transform().setRotation(30);
    Walker& player = level.walker({0, 3});
    level.step(60);
    player.speed = GENERATE(-8.0f, 0.0f, 8.0f);
    level.step(10);
    REQUIRE(player.controller.grounded());
    const Vec2 before = positionOf(player.controller);
    player.velocity.y = 14;
    level.step(1);
    CHECK_FALSE(player.controller.grounded());
    CHECK(player.velocity.y > 13.0f);
    level.step(9);
    CHECK_FALSE(player.controller.grounded());
    CHECK(positionOf(player.controller).y > before.y + 1.5f);
}

TEST_CASE("a fast character follows the ground down only as far as its snap distance") {
    Level level;
    level.object("Ground").addComponent<Outline>()->set({{{-40, -30}, {30, -30}, {30, -25.2f}, {0, 0}, {-40, 0}}});
    Walker& player = level.walker({-10, 0.95f});
    const bool snaps = GENERATE(true, false);
    player.controller.setSnapDistance(snaps ? 0.35f : 0.05f);
    level.step(10);
    player.speed = 20;  // the ground gets 0.28 lower in each step
    int inAir = 0;
    for (int i = 0; i < 60; ++i) {
        level.step(1);
        inAir += player.controller.grounded() ? 0 : 1;
    }
    CHECK((inAir == 0) == snaps);
    CHECK(positionOf(player.controller).x > 5.0f);
}

TEST_CASE("without ground, a character slides along a slanted wall in the same way from every side") {
    Level level(R"({"gravity": [0, 0]})");
    level.box("Wall", {0, 0}, {40, 1});
    GameObject& wall = *level.world->scene().find("Wall");
    const float angle = GENERATE(0.0f, 90.0f, 180.0f, 270.0f);
    wall.transform().setRotation(angle);
    GameObject& object = level.object("Player");
    auto& controller = *object.addComponent<CharacterController>();
    controller.setSize({1, 1});  // round, so that every direction is the same
    controller.setHasGround(false);
    // Outside of the wall, and moving into it at 45 degrees.
    const auto turned = [&](Vec2 v) { return rotated(v, toRadians(angle)); };
    object.transform().setPosition(turned({-5, 1.5f}));
    MoveResult last;
    level.script(object, [&](float dt) { last = controller.move(turned({4, -4}), dt); });
    level.step(60);
    const Vec2 end = rotated(object.transform().worldPosition(), -toRadians(angle));
    CHECK(end.x == Approx(-1.0f).margin(0.02));
    CHECK(end.y == Approx(1.0f).margin(0.01));
    CHECK(last.hitWall);
    CHECK_FALSE(last.grounded);
    CHECK_FALSE(last.hitCeiling);
    CHECK(length(last.velocity - turned({4, 0})) < 0.01f);
}

// --- One-way platforms -------------------------------------------------------------------------------------------

TEST_CASE("a character jumps up through a one-way platform, lands on it, and drops through it") {
    Level level;
    level.box("Ground", {0, -0.5f}, {40, 1});
    oneWay(level, "Platform", {0, 2});
    Walker& player = level.walker({0, 0.95f});
    level.step(10);
    player.velocity.y = 16;
    float highest = 0.0f;
    for (int i = 0; i < 90; ++i) {
        level.step(1);
        highest = std::max(highest, positionOf(player.controller).y);
        CHECK_FALSE(player.last.hitCeiling);
    }
    CHECK(highest > 3.8f);
    CHECK(player.controller.grounded());
    CHECK(positionOf(player.controller).y == Approx(2.125f + standing).margin(0.01));
    CHECK(player.last.groundNormal.y == Approx(1.0f));

    player.controller.dropThrough();
    level.step(90);
    CHECK(player.controller.grounded());
    CHECK(positionOf(player.controller).y == Approx(standing).margin(0.01));
    // It works again afterwards.
    player.velocity.y = 16;
    level.step(90);
    CHECK(positionOf(player.controller).y == Approx(2.125f + standing).margin(0.01));
}

TEST_CASE("a character that jumps too low falls back through a one-way platform") {
    Level level;
    level.box("Ground", {0, -0.5f}, {40, 1});
    oneWay(level, "Platform", {0, 1.2f});
    Walker& player = level.walker({0, 0.95f});
    level.step(10);
    // The feet get as high as 0.1 to 1.6, in small steps around the top of the platform.
    const float speed = GENERATE(range(3.0f, 11.0f, 0.5f));
    INFO(speed);
    player.velocity.y = speed;
    float highest = 0.0f;
    for (int i = 0; i < 90; ++i) {
        level.step(1);
        highest = std::max(highest, positionOf(player.controller).y - standing);
    }
    const bool isAbove = highest >= 1.325f;
    CHECK(positionOf(player.controller).y == Approx(isAbove ? 1.325f + standing : standing).margin(0.01));
}

TEST_CASE("a character walks through the side of a one-way platform at constant speed") {
    Level level;
    level.box("Ground", {0, -0.5f}, {40, 1});
    oneWay(level, "Platform", {0, 0.5f});
    Walker& player = level.walker({-6, 0.95f});
    level.step(10);
    player.speed = 6;
    player.forget();
    level.step(120);
    CHECK(player.slowest == Approx(6.0f).margin(0.01));
    CHECK(player.highest < 0.91f);
    CHECK_FALSE(player.last.hitWall);
}

TEST_CASE("a fast character lands on a thin one-way platform") {
    Level level;
    oneWay(level, "Platform", {0, 0}, {4, 0.05f});
    Walker& player = level.walker({0, 30});
    player.velocity.y = -200;
    level.step(60);
    CHECK(player.controller.grounded());
    CHECK(positionOf(player.controller).y == Approx(0.025f + standing).margin(0.01));
}

TEST_CASE("a character walks from solid ground onto a one-way platform beside it and back") {
    Level level;
    level.box("Ground", {-10, -0.5f}, {20, 1});
    oneWay(level, "Platform", {5, -0.125f}, {10, 0.25f});
    level.box("Wall", {10.5f, 0}, {1, 6});
    Walker& player = level.walker({-3, 0.95f});
    level.step(10);
    player.speed = 6;
    player.forget();
    level.step(110);
    CHECK(player.slowest == Approx(6.0f).margin(0.01));
    CHECK(player.highest < 0.91f);
    level.step(60);  // now at the wall
    CHECK(player.last.hitWall);
    CHECK(player.controller.grounded());
    CHECK(positionOf(player.controller).y == Approx(standing).margin(0.01));
    player.speed = -6;
    player.forget();
    level.step(100);
    CHECK(player.slowest == Approx(6.0f).margin(0.01));
    CHECK(player.controller.grounded());
}

TEST_CASE("a one-way platform blocks in the direction of its own up axis") {
    Level level;
    GameObject& platform = oneWay(level, "Platform", {0, 0});
    const bool upsideDown = GENERATE(false, true);
    platform.transform().setRotation(upsideDown ? 180.0f : 20.0f);
    Walker& player = level.walker({0, 3});
    level.step(60);
    CHECK(player.controller.grounded() != upsideDown);
}

TEST_CASE("a crate thrown from below passes through a one-way platform and lands on it") {
    Level level;
    level.box("Ground", {0, -0.5f}, {40, 1});
    oneWay(level, "Platform", {0, 3});
    Rigidbody& crate = level.body("Crate", {0, 0.5f});
    Script& script = level.script(crate.gameObject());
    level.step(10);
    script.take();
    const float speed = GENERATE(9.0f, 10.0f, 14.0f);
    crate.setVelocity({0, speed});
    float highest = 0.0f;
    for (int i = 0; i < 240; ++i) {
        level.step(1);
        highest = std::max(highest, positionOf(crate).y);
    }
    CHECK(highest > 4.0f);
    CHECK(positionOf(crate).y == Approx(3.125f + 0.5f).margin(0.02));
    // Passing through is no collision.
    CHECK(script.take() == Lines{"CollisionEnd Ground", "CollisionBegin Platform"});
}

TEST_CASE("a crate that does not get above a one-way platform falls back") {
    Level level;
    level.box("Ground", {0, -0.5f}, {40, 1});
    oneWay(level, "Platform", {0, 2});
    Rigidbody& crate = level.body("Crate", {0, 0.5f});
    level.step(10);
    const float speed = GENERATE(range(4.0f, 6.3f, 0.1f));
    INFO(speed);
    crate.setVelocity({0, speed});
    float highest = 0.0f;
    for (int i = 0; i < 200; ++i) {
        level.step(1);
        highest = std::max(highest, positionOf(crate).y);
    }
    REQUIRE(highest < 2.6f);
    CHECK(positionOf(crate).y == Approx(0.5f).margin(0.02));
}

TEST_CASE("crates of any speed land on a one-way platform and stay there") {
    Level level;
    const bool isOneWay = GENERATE(true, false);
    oneWay(level, "Platform", {0, 0}, {10, 0.25f}).getComponent<BoxCollider>()->setOneWay(isOneWay);
    Rigidbody& crate = level.body("Crate", {0, 5});
    const float angle = GENERATE(0.0f, 30.0f);
    crate.transform().setRotation(angle);
    const float speed = GENERATE(0.0f, 3.0f, 8.0f, 12.0f, 20.0f);
    INFO(speed << " " << angle << " " << isOneWay);
    crate.setVelocity({0, -speed});
    level.step(300);
    CHECK(positionOf(crate).y == Approx(0.625f).margin(0.03));
}

TEST_CASE("a trigger that is also one-way detects as usual and blocks nothing") {
    Level level;
    level.box("Ground", {0, -0.5f}, {40, 1});
    GameObject& zone = oneWay(level, "Zone", {0, 2});
    zone.getComponent<BoxCollider>()->setTrigger(true);
    Script& script = level.script(zone);
    Walker& player = level.walker({0, 5});
    level.step(90);
    CHECK(positionOf(player.controller).y == Approx(standing).margin(0.01));
    CHECK(script.take() == Lines{"TriggerBegin Player", "TriggerEnd Player"});
}

TEST_CASE("queries see one-way platforms from every side") {
    Level level;
    oneWay(level, "Platform", {0, 0});
    level.step(1);
    CHECK(level.service().raycast({0, -2}, {0, 2})->has_value());
    CHECK(level.service().raycast({0, 2}, {0, -2})->has_value());
    CHECK(level.service().overlapPoint({0, 0})->size() == 1);
}

// --- Moving platforms --------------------------------------------------------------------------------------------

TEST_CASE("a character without input keeps its place on a moving platform, whichever script runs first") {
    Level level;
    const bool characterFirst = GENERATE(false, true);
    const bool isOneWay = GENERATE(false, true);
    const int kind = GENERATE(0, 1, 2, 3);
    INFO(kind << " " << isOneWay);
    Walker* player = characterFirst ? &level.walker({1, 0.125f + 0.95f}) : nullptr;
    GameObject& platform = level.box("Platform", {0, 0}, {6, 0.25f});
    platform.getComponent<BoxCollider>()->setOneWay(isOneWay);
    moving(level, platform, [kind](float time) -> corgi::Transform::Pose {
        const float t = std::max(time - 0.5f, 0.0f);
        const float wave = std::sin(t * 3.0f);
        switch (kind) {
            case 0: return {{wave * 4.0f, 0}, 0};
            case 1: return {{0, wave * 3.0f}, 0};
            case 2: return {{wave * 4.0f, (1.0f - std::cos(t * 5.0f)) * 2.0f}, 0};
            default: return {{0, 0}, wave * 15.0f};
        }
    });
    if (!player) {
        player = &level.walker({1, 0.125f + 0.95f});
    }
    level.step(20);
    REQUIRE(player->controller.grounded());
    const auto place = [&] {
        // Where the round end of the capsule touches the platform.
        const Vec2 center = positionOf(player->controller) - Vec2{0, 0.5f};
        return platform.transform().toLocal(center - player->last.groundNormal * 0.4f);
    };
    const Vec2 before = place();
    for (int i = 0; i < 300; ++i) {
        level.step(1);
        INFO(i);
        REQUIRE(player->controller.grounded());
        // The normal is known since the last move, while a platform turns further.
        REQUIRE(distance(place(), before) < (kind == 3 ? 0.02f : 0.01f));
    }
}

TEST_CASE("the movement of a character on a platform is blended like that of the platform") {
    Level level;
    GameObject& platform = moving(level, level.box("Platform", {0, 0}, {10, 0.25f}),
                                  [](float time) -> corgi::Transform::Pose { return {{time * 6.0f, 0}, 0}; });
    Walker& player = level.walker({0, 0.125f + 0.95f});
    level.step(30);
    const auto gap = [&](float alpha) {
        return player.controller.transform().renderMatrix(alpha).translation.x -
               platform.transform().renderMatrix(alpha).translation.x;
    };
    CHECK(gap(0.0f) == Approx(gap(1.0f)).margin(1e-4));
    CHECK(gap(0.3f) == Approx(gap(1.0f)).margin(1e-4));
}

TEST_CASE("a character on a platform learns its velocity and can jump with it") {
    Level level;
    moving(level, level.box("Platform", {0, 0}, {10, 0.25f}),
           [](float time) -> corgi::Transform::Pose { return {{time * 6.0f, 0}, 0}; });
    Walker& player = level.walker({0, 0.125f + 0.95f});
    level.step(30);
    CHECK(player.last.groundVelocity.x == Approx(6.0f).margin(0.01));
    CHECK(player.last.velocity.x == Approx(0.0f).margin(1e-3));
    const float before = positionOf(player.controller).x;
    player.velocity.y = 14;
    level.step(5);
    CHECK(player.last.groundVelocity == Vec2{});
    CHECK(positionOf(player.controller).x == Approx(before).margin(0.01));
}

TEST_CASE("a wall stops a character that a platform carries into it") {
    Level level;
    moving(level, level.box("Platform", {0, 0}, {6, 0.25f}),
           [](float time) -> corgi::Transform::Pose { return {{time * 3.0f, 0}, 0}; });
    level.box("Wall", {3, 2}, {1, 3});
    Walker& player = level.walker({0, 0.125f + 0.95f});
    level.step(90);
    CHECK(positionOf(player.controller).x == Approx(2.1f).margin(0.02));
    CHECK(positionOf(player.controller).y == Approx(0.125f + standing).margin(0.01));
    CHECK(player.controller.grounded());
}

TEST_CASE("a character pressed against a ceiling by a platform stays below it, and is free again afterwards") {
    Level level;
    moving(level, level.box("Platform", {0, 0}, {6, 0.5f}),
           [](float time) -> corgi::Transform::Pose { return {{0, std::sin(time * 2.0f) * 1.5f}, 0}; });
    level.box("Ceiling", {0, 3.8f}, {10, 1});  // its lower side is at 3.3, and the platform rises to 1.75
    Walker& player = level.walker({0, 0.25f + 0.95f});
    for (int i = 0; i < 400; ++i) {
        level.step(1);
        INFO(i);
        REQUIRE(positionOf(player.controller).y < 3.3f - standing + 0.05f);
    }
    CHECK(positionOf(player.controller).x == Approx(0.0f).margin(0.05));
    CHECK(positionOf(player.controller).y > -1.0f);
}

TEST_CASE("a character lands on a one-way platform that rises quickly") {
    Level level;
    const float speed = GENERATE(2.0f, 6.0f, 12.0f);
    INFO(speed);
    GameObject& platform = moving(level, oneWay(level, "Platform", {0, 0}),
                                  [speed](float time) -> corgi::Transform::Pose { return {{0, time * speed}, 0}; });
    Walker& player = level.walker({0, 0});
    player.controller.transform().setPosition({0, 5});
    level.step(90);
    CHECK(player.controller.grounded());
    CHECK(positionOf(player.controller).y ==
          Approx(platform.transform().worldPosition().y + 0.125f + standing).margin(0.01));
}

TEST_CASE("a character that teleports leaves its platform behind") {
    Level level;
    moving(level, level.box("Platform", {0, 0}, {6, 0.25f}),
           [](float time) -> corgi::Transform::Pose { return {{time * 3.0f, 0}, 0}; });
    level.box("Ground", {50, -0.5f}, {20, 1});
    Walker& player = level.walker({0, 0.125f + 0.95f});
    level.step(20);
    REQUIRE(player.controller.grounded());
    player.controller.transform().teleport({50, 0.9025f});
    level.step(1);
    CHECK(positionOf(player.controller).x == Approx(50.0f).margin(1e-3));
    level.step(20);
    CHECK(positionOf(player.controller).x == Approx(50.0f).margin(1e-3));
}

TEST_CASE("a character rides on a crate that physics moves") {
    Level level;
    level.box("Ground", {0, -0.5f}, {100, 1}).getComponent<BoxCollider>()->setFriction(0.0f);
    Rigidbody& crate = level.body("Crate", {0, 0.5f}, {3, 1});
    crate.gameObject().getComponent<BoxCollider>()->setFriction(0.0f);
    Walker& player = level.walker({0, 1.95f});
    level.step(30);
    crate.setVelocity({4, 0});
    level.step(60);
    CHECK(positionOf(crate).x > 3.0f);
    CHECK(positionOf(player.controller).x == Approx(positionOf(crate).x).margin(0.05));
    CHECK(player.controller.grounded());
}
