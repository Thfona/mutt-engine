#include <cmath>

#include "physics_fixture.h"

using namespace mutt;
using namespace mutt::boxer;
using namespace mutt::boxer::test;
using Lines = std::vector<std::string>;

namespace {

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

}  // namespace

TEST_CASE("a character lands and is grounded") {
    Level level;
    level.box("Ground", {0, -0.5f}, {20, 1});
    Walker& player = level.walker({0, 3});
    level.step(5);
    CHECK_FALSE(player.controller.grounded());
    level.step(60);
    CHECK(player.controller.grounded());
    CHECK(player.last.groundNormal.y == Approx(1.0f));
    CHECK_FALSE(player.last.hitWall);
    CHECK_FALSE(player.last.hitCeiling);
    CHECK(positionOf(player.controller).y == Approx(0.9f).margin(0.01));
    CHECK(player.velocity.y == Approx(0.0f).margin(1e-3));
    // The next jump starts from rest, and it leaves the ground at once.
    player.velocity.y = 14.0f;
    level.step(1);
    CHECK_FALSE(player.controller.grounded());
    CHECK(player.velocity.y > 13.0f);
}

TEST_CASE("a character does not catch on tile seams") {
    Level level;
    // 100 tiles, once as separate boxes and once as a merged outline with a point at every seam.
    const bool separate = GENERATE(true, false);
    if (separate) {
        for (int i = 0; i < 100; ++i) {
            level.box("Tile", {static_cast<float>(i) + 0.5f, -0.5f}, {1, 1});
        }
    } else {
        std::vector<Vec2> outline{{0, -1}, {100, -1}};
        for (int i = 100; i >= 0; --i) {
            outline.push_back({static_cast<float>(i), 0});
        }
        level.object("Tiles").addComponent<Outline>()->set({outline});
    }
    const float speed = GENERATE(1.0f, 8.0f, 25.0f);
    Walker& player = level.walker({2, 0.95f});
    level.step(10);
    player.speed = speed;
    player.forget();
    level.step(static_cast<int>(95.0f / speed * 60.0f));
    // Positions near 100 are rounded to about 0.00001 units, which is 0.0005 units per second.
    CHECK(player.slowest == Approx(speed).margin(0.005));
    CHECK(player.highest < 0.91f);
    CHECK(player.controller.grounded());
    CHECK_FALSE(player.last.hitWall);
}

TEST_CASE("a sliding box crosses merged tiles at constant speed") {
    Level level;
    std::vector<Vec2> outline{{0, -1}, {100, -1}};
    for (int i = 100; i >= 0; --i) {
        outline.push_back({static_cast<float>(i), 0});
    }
    level.object("Tiles").addComponent<Outline>()->set({outline});
    Rigidbody& crate = level.body("Crate", {2, 0.5f});
    Script& script = level.script(crate.gameObject(), [&](float) { crate.setVelocity({8, crate.velocity().y}); });
    level.step(20);
    float highest = 0.0f;
    float slowest = 1e9f;
    for (int i = 0; i < 600; ++i) {
        const float before = positionOf(crate).x;
        level.step(1);
        slowest = std::min(slowest, (positionOf(crate).x - before) * 60.0f);
        highest = std::max(highest, positionOf(crate).y);
    }
    CHECK(slowest > 7.8f);
    CHECK(highest < 0.51f);
    CHECK(std::abs(crate.transform().rotation()) < 0.1f);
    CHECK(script.take() == Lines{"CollisionBegin Tiles"});
}

TEST_CASE("walls and ceilings are reported") {
    Level level;
    level.box("Ground", {0, -0.5f}, {20, 1});
    level.box("Wall", {3, 2}, {1, 5});
    level.box("Ceiling", {0, 3}, {20, 1});
    Walker& player = level.walker({0, 1});
    player.speed = 5;
    level.step(60);
    CHECK(player.last.hitWall);
    CHECK(player.last.grounded);
    CHECK_FALSE(player.last.hitCeiling);
    CHECK(player.velocity.x == Approx(0.0f).margin(1e-3));
    CHECK(positionOf(player.controller).x == Approx(2.1f).margin(0.01));

    player.speed = 0;
    player.velocity.y = 30;
    level.step(2);
    CHECK(player.last.hitCeiling);
    CHECK(player.velocity.y <= 0.01f);
}

TEST_CASE("only surfaces up to the largest ground angle are ground") {
    Level level;
    GameObject& slope = level.box("Slope", {0, 0}, {40, 1});
    const float angle = GENERATE(0.0f, 30.0f, 49.0f, 52.0f, 70.0f);
    slope.transform().setRotation(angle);
    Walker& player = level.walker({0, 4});
    level.step(60);
    CHECK(player.last.grounded == (angle <= 50.0f));
    CHECK(player.last.hitWall == (angle > 50.0f));
}

TEST_CASE("a fast character does not pass through a thin wall") {
    Level level;
    level.box("Ground", {0, -0.5f}, {400, 1});
    level.box("Wall", {30, 2}, {0.05f, 6});
    Walker& player = level.walker({0, 1});
    player.speed = 600;
    level.step(30);
    CHECK(positionOf(player.controller).x < 30.0f);
    CHECK(player.last.hitWall);
}

TEST_CASE("a character is stopped neither by triggers nor by itself nor by other characters") {
    Level level;
    level.box("Ground", {0, -0.5f}, {40, 1});
    level.box("Zone", {2, 1}, {1, 2}).getComponent<BoxCollider>()->setTrigger(true);
    Walker& player = level.walker({0, 1});
    Walker& other = level.walker({4, 1});
    level.step(20);
    player.speed = 6;
    level.step(60);
    CHECK(positionOf(player.controller).x == Approx(6.0f).epsilon(0.01));
    CHECK(positionOf(other.controller).x == Approx(4.0f));
}

TEST_CASE("triggers detect characters") {
    Level level;
    level.box("Ground", {0, -0.5f}, {40, 1});
    GameObject& zone = level.box("Zone", {3, 1}, {1, 1});
    zone.getComponent<BoxCollider>()->setTrigger(true);
    Script& script = level.script(zone);
    Walker& player = level.walker({0, 1});
    player.speed = 6;
    level.step(30);
    CHECK(script.take() == Lines{"TriggerBegin Player"});
    level.step(30);
    CHECK(script.take() == Lines{"TriggerEnd Player"});
}

TEST_CASE("a character sends the usual collision events") {
    Level level;
    GameObject& ground = level.box("Ground", {0, -0.5f}, {40, 1});
    Script& groundScript = level.script(ground);
    level.box("Wall", {3, 2}, {1, 4});
    Walker& player = level.walker({0, 1});
    player.speed = 5;
    level.step(120);
    CHECK(player.script.take() == Lines{"CollisionBegin Ground", "CollisionBegin Wall"});
    CHECK(groundScript.take() == Lines{"CollisionBegin Player"});
    REQUIRE(player.script.collisions.size() == 2);
    CHECK(player.script.collisions[0].normal.y == Approx(1.0f));
    CHECK(player.script.collisions[1].normal.x == Approx(-1.0f));
    CHECK(player.script.collisions[1].selfCollider == player.controller.handle());

    player.speed = 0;
    player.velocity.y = 14;
    level.step(5);
    CHECK(player.script.take().front() == "CollisionEnd Ground");
    ground.destroy();
    // The contact already ended, so losing the ground sends nothing more. The script of the ground is gone as well.
    level.step(2);
    CHECK(player.script.take().empty());
}

TEST_CASE("dynamic bodies cannot pass through a character, and a character does not push them") {
    Level level;
    level.box("Ground", {0, -0.5f}, {40, 1});
    Walker& player = level.walker({0, 1});
    Rigidbody& crate = level.body("Crate", {3, 0.5f});
    level.step(30);
    player.speed = 5;
    level.step(60);
    CHECK(positionOf(crate).x == Approx(3.0f).margin(0.05));
    CHECK(positionOf(player.controller).x < 2.2f);

    player.speed = 0;
    level.step(5);
    const float still = positionOf(player.controller).x;
    crate.setVelocity({-20, 0});
    level.step(60);
    CHECK(positionOf(crate).x > still);
    CHECK(positionOf(player.controller).x == Approx(still).margin(0.02));
}

TEST_CASE("a character that is moved by its transform teleports") {
    Level level;
    level.box("Ground", {0, -0.5f}, {400, 1});
    Walker& player = level.walker({0, 0.9f});
    level.step(10);
    player.controller.transform().setPosition({100, 0.9f});
    level.step(1);
    CHECK(positionOf(player.controller).x == Approx(100.0f));
    CHECK(player.controller.transform().renderMatrix(0.0f).translation.x == Approx(100.0f));
    // Queries find it at its new place only.
    CHECK(level.service().overlapPoint({100, 1})->size() == 1);
    CHECK(level.service().overlapPoint({0, 1})->empty());
}

TEST_CASE("the movement of a character is blended between fixed steps") {
    Level level;
    level.box("Ground", {0, -0.5f}, {400, 1});
    Walker& player = level.walker({0, 0.9f});
    player.speed = 6;
    level.step(10);
    const float now = positionOf(player.controller).x;
    CHECK(player.controller.transform().renderMatrix(0.5f).translation.x == Approx(now - 0.05f).margin(1e-3));
}

TEST_CASE("a character on a layer that ignores a wall walks through it") {
    Level level(R"({"layers": ["default", "player", "gate"], "ignore": [["player", "gate"]]})");
    level.box("Ground", {0, -0.5f}, {40, 1});
    level.box("Gate", {3, 2}, {1, 4}).getComponent<BoxCollider>()->setLayer("gate");
    Walker& player = level.walker({0, 1});
    player.controller.setLayer("player");
    player.speed = 6;
    level.step(60);
    CHECK(positionOf(player.controller).x == Approx(6.0f).epsilon(0.02));
}

TEST_CASE("a character is pushed out of a solid object") {
    Level level;
    level.box("Ground", {0, -0.5f}, {40, 1});
    Walker& player = level.walker({0, 0.8f});
    level.step(5);
    CHECK(positionOf(player.controller).y == Approx(0.9f).margin(0.01));
}

TEST_CASE("colliders of child objects follow a character without stopping it") {
    Level level;
    level.box("Ground", {0, -0.5f}, {40, 1});
    Walker& player = level.walker({0, 1});
    GameObject& shield = level.box("Shield", {0.6f, 0}, {0.4f, 1}, &player.controller.gameObject());
    player.speed = 6;
    level.step(60);
    CHECK(positionOf(player.controller).x == Approx(6.0f).epsilon(0.02));
    CHECK(shield.transform().worldPosition().x == Approx(6.6f).epsilon(0.02));
    CHECK(level.service().overlapPoint({6.7f, 1})->size() == 1);
}

TEST_CASE("moving a character outside a fixed step is reported during development") {
    Level level;
    Walker& player = level.walker({0, 0});
    level.step(1);
    level.run(Phase::Update);
    player.controller.move({1, 0}, 0.01f);
    CHECK(level.log->count(beagle::Severity::Warning) == (MUTT_DEV ? 1 : 0));
}
