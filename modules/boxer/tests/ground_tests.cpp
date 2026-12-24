#include <cmath>

#include "mutt/boxer/ground.h"
#include "walker.h"

using namespace mutt;
using namespace mutt::boxer;
using namespace mutt::boxer::test;

namespace {

struct Editor : Physics {
    PhysicsSettings settings;
    explicit Editor(const char* section = "{}") : Physics(section, corgi::WorldMode::Edit) {
        settings = *readPhysicsSettings(registry, *collie::parse(section));
    }
    std::optional<float> distance(GameObject& object, const GroundOptions& options = {}) {
        return distanceToGround(*world, object, settings, options);
    }
};

}  // namespace

TEST_CASE("a character is put where it stands in the game") {
    Level game;
    const float slope = GENERATE(0.0f, 25.0f, -25.0f);
    game.box("Ground", {0, 0}, {40, 1}).transform().setRotation(slope);
    Walker& walker = game.walker({0.3f, 4});
    GameObject& player = walker.controller.gameObject();
    game.run(Phase::Structure);
    const auto down = distanceToGround(*game.world, player, {});
    REQUIRE(down);
    const Vec2 expected = player.transform().worldPosition() - Vec2{0, *down};

    player.transform().setPosition(expected);
    game.step(30);

    CHECK(walker.last.grounded);
    // Gravity pulls it a little along a slope before it stands, so the space above the ground is compared.
    CHECK(distance(positionOf(walker.controller), expected) < 0.02f);
    CHECK(*distanceToGround(*game.world, player, {}) == Approx(0.0f).margin(0.001));
}

TEST_CASE("an object stops at the highest ground below it, and stays when it is moved again") {
    Editor editor;
    editor.box("Floor", {0, -5}, {10, 1});
    editor.box("Shelf", {0, 0}, {1, 1});
    editor.box("Roof", {0, 9}, {10, 1});
    GameObject& crate = editor.box("Crate", {0.6f, 4}, {1, 1});

    const auto distance = editor.distance(crate);
    REQUIRE(distance);
    CHECK(*distance == Approx(3.0f).margin(1e-4));
    crate.transform().setPosition({0.6f, 4 - *distance});
    CHECK(*editor.distance(crate) == Approx(0.0f).margin(1e-4));
}

TEST_CASE("a round object lands on a corner and on a slope") {
    Editor editor;
    GameObject& ball = editor.object("Ball", {0, 5});
    ball.addComponent<CircleCollider>()->setRadius(0.5f);
    SECTION("corner") {
        editor.box("Step", {1.3f, 0}, {2, 1});  // its corner is 0.3 units to the right of the middle
        CHECK(*editor.distance(ball) == Approx(5 - 0.5f - 0.4f).margin(1e-3));
    }
    SECTION("slope") {
        editor.box("Slope", {0, 0}, {20, 2}).transform().setRotation(45);
        CHECK(*editor.distance(ball) == Approx(5 - 1.5f * std::sqrt(2.0f)).margin(1e-3));
    }
}

TEST_CASE("an object fits into a gap of its own width") {
    Editor editor;
    editor.box("Left", {-1, 0}, {1, 1});
    editor.box("Right", {1, 0}, {1, 1});
    editor.box("Floor", {0, -3}, {5, 1});
    GameObject& crate = editor.box("Crate", {0, 3}, {1, 1});
    CHECK(*editor.distance(crate) == Approx(5.0f).margin(1e-4));
}

TEST_CASE("an object falls through what it is inside of") {
    Editor editor;
    editor.box("Ground", {0, 0}, {4, 1});
    Outline& outline = *editor.object("Level", {0, -2}).addComponent<Outline>();
    outline.set({{{-3, -1}, {3, -1}, {3, 0}, {-3, 0}}});
    editor.box("Bottom", {0, -9}, {4, 1});
    GameObject& crate = editor.box("Crate", {0, 0.8f}, {1, 1});
    CHECK(*editor.distance(crate) == Approx(2.3f).margin(1e-4));
    crate.transform().setPosition({0, -1.8f});
    CHECK(*editor.distance(crate) == Approx(6.2f).margin(1e-4));
}

TEST_CASE("triggers, other layers, switched off colliders, and what is ignored are no ground") {
    Editor editor(R"({"layers": ["default", "ghost", "water"], "ignore": [["ghost", "water"]]})");
    editor.box("Trigger", {0, 3}, {1, 1}).getComponent<BoxCollider>()->setTrigger(true);
    editor.box("Off", {0, 2}, {1, 1}).setActive(false);
    editor.box("Water", {0, 1}, {1, 1}).getComponent<BoxCollider>()->setLayer("water");
    GameObject& other = editor.box("Other", {0, 0}, {1, 1});
    GameObject& ghost = editor.box("Ghost", {0, 6}, {1, 1});
    ghost.getComponent<BoxCollider>()->setLayer("ghost");

    CHECK(*editor.distance(ghost) == Approx(5.0f).margin(1e-4));
    const std::vector ignored{other.handle()};
    CHECK_FALSE(editor.distance(ghost, {.ignored = ignored}));
    CHECK_FALSE(editor.distance(other));
    // A child with a layer of its own is stopped by other things.
    editor.box("Child", {0, 0}, {0.5f, 0.5f}, &ghost);
    CHECK(*editor.distance(ghost) == Approx(4.25f).margin(1e-4));
}

TEST_CASE("a one-way platform holds what comes from above it") {
    Editor editor;
    GameObject& platform = editor.box("Platform", {0, 0}, {4, 1});
    platform.getComponent<BoxCollider>()->setOneWay(true);
    GameObject& crate = editor.box("Crate", {0, 5}, {1, 1});
    CHECK(*editor.distance(crate) == Approx(4.0f).margin(1e-4));
    platform.transform().setRotation(180);
    CHECK_FALSE(editor.distance(crate));
}

TEST_CASE("an object without a collider lands with its picture") {
    Editor editor;
    editor.box("Ground", {0, 0}, {4, 1});
    GameObject& tree = editor.object("Tree", {0, 5});
    CHECK_FALSE(editor.distance(tree));
    CHECK(*editor.distance(tree, {.picture = Rect{-1, 3, 2, 4}}) == Approx(2.5f).margin(1e-4));
    CHECK(*editor.distance(tree, {.picture = Rect{0, 5, 0, 0}}) == Approx(4.5f).margin(1e-4));
}

TEST_CASE("a character lands with its capsule and not with the colliders that move with it") {
    Editor editor;
    editor.box("Ground", {0, 0}, {4, 1});
    GameObject& player = editor.object("Player", {0, 5});
    player.addComponent<CharacterController>()->setSize({1, 2});
    editor.box("Shield", {0, -2}, {1, 1}, &player);
    CHECK(*editor.distance(player) == Approx(3.5f - 0.0025f).margin(1e-4));
}
