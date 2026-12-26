#include "physics_fixture.h"

#include "mutt/beagle/statistics.h"

using namespace mutt;
using namespace mutt::boxer;
using namespace mutt::boxer::test;

TEST_CASE("a dynamic body falls and comes to rest on the ground") {
    Physics physics;
    Rigidbody& crate = physics.body("Crate", {0, 5});
    physics.box("Ground", {0, -0.5f}, {20, 1});

    physics.step(1);
    CHECK(crate.velocity().y == Approx(-10.0f / 60.0f).epsilon(0.01));
    physics.step(240);
    CHECK(positionOf(crate).y == Approx(0.5f).margin(0.02));
    CHECK(length(crate.velocity()) < 0.01f);
}

TEST_CASE("kinematic and static bodies ignore gravity and forces") {
    Physics physics;
    Rigidbody& kinematic = physics.body("Kinematic", {0, 5});
    kinematic.setBodyType(BodyType::Kinematic);
    Rigidbody& still = physics.body("Static", {5, 5});
    still.setBodyType(BodyType::Static);

    kinematic.applyImpulse({100, 0});
    still.applyImpulse({100, 0});
    physics.step(30);
    CHECK(positionOf(kinematic) == Vec2{0, 5});
    CHECK(positionOf(still) == Vec2{5, 5});
}

TEST_CASE("an impulse changes the velocity by its size divided by the mass") {
    Physics physics;
    Rigidbody& crate = physics.body("Crate", {0, 0}, {3, 2});
    crate.setMass(4);
    crate.setGravityScale(0);
    physics.step();

    crate.applyImpulse({8, 0});
    CHECK(crate.velocity().x == Approx(2.0f));
    CHECK(crate.angularVelocity() == 0.0f);
    crate.applyImpulse({0, 4}, positionOf(crate) + Vec2{1, 0});
    CHECK(crate.velocity().y == Approx(1.0f));
    CHECK(crate.angularVelocity() > 0.0f);
}

TEST_CASE("an impulse given before the first step is not lost") {
    Physics physics;
    Rigidbody& crate = physics.body("Crate", {0, 0});
    crate.setGravityScale(0);

    crate.applyImpulse({6, 0});
    physics.step(60);
    CHECK(positionOf(crate).x == Approx(6.0f).epsilon(0.01));
}

TEST_CASE("a force acts for one step") {
    Physics physics;
    Rigidbody& crate = physics.body("Crate", {0, 0});
    crate.setGravityScale(0);
    crate.setMass(2);
    physics.step();

    crate.applyForce({120, 0});
    physics.step(1);
    CHECK(crate.velocity().x == Approx(1.0f).epsilon(0.01));
    physics.step(5);
    CHECK(crate.velocity().x == Approx(1.0f).epsilon(0.01));
}

TEST_CASE("a torque turns a body unless its rotation is fixed") {
    Physics physics;
    Rigidbody& free = physics.body("Free", {0, 0});
    Rigidbody& fixed = physics.body("Fixed", {5, 0});
    for (Rigidbody* body : {&free, &fixed}) {
        body->setGravityScale(0);
    }
    fixed.setFixedRotation(true);
    physics.step();

    free.applyAngularImpulse(1);
    fixed.applyAngularImpulse(1);
    physics.step(10);
    CHECK(free.transform().rotation() > 1.0f);
    CHECK(fixed.transform().rotation() == 0.0f);
}

TEST_CASE("damping slows a body down") {
    Physics physics;
    Rigidbody& crate = physics.body("Crate", {0, 0});
    crate.setGravityScale(0);
    crate.setLinearDamping(2);
    crate.setVelocity({10, 0});
    physics.step(60);
    CHECK(crate.velocity().x < 3.0f);
    CHECK(crate.velocity().x > 0.5f);
}

TEST_CASE("a fast body does not pass through a thin wall") {
    Physics physics;
    Rigidbody& bullet = physics.body("Bullet", {0, 0}, {0.2f, 0.2f});
    bullet.setGravityScale(0);
    bullet.setVelocity({300, 0});
    physics.box("Wall", {20, 0}, {0.05f, 10});
    physics.step(30);
    CHECK(positionOf(bullet).x < 20.0f);
}

TEST_CASE("a dynamic body that is moved by a script teleports and keeps its velocity") {
    Physics physics;
    Rigidbody& crate = physics.body("Crate", {0, 0});
    crate.setGravityScale(0);
    crate.setVelocity({6, 0});
    physics.step(2);

    crate.transform().setPosition({100, 50});
    physics.step(1);
    CHECK(positionOf(crate).x == Approx(100.1f).margin(0.01));
    CHECK(positionOf(crate).y == Approx(50.0f));
    CHECK(crate.velocity().x == Approx(6.0f));
    // It is not blended from the old position.
    CHECK(crate.transform().renderMatrix(0.0f).translation.x == Approx(100.0f).margin(0.01));
}

TEST_CASE("a dynamic child keeps its place in the world when its parent moves") {
    Physics physics;
    GameObject& parent = physics.object("Parent", {10, 0});
    GameObject& child = physics.box("Child", {1, 0}, {1, 1}, &parent);
    Rigidbody* crate = child.addComponent<Rigidbody>();
    crate->setGravityScale(0);
    physics.step(2);

    parent.transform().setPosition({50, 0});
    physics.step(1);
    CHECK(positionOf(*crate).x == Approx(11.0f));
    CHECK(child.transform().position().x == Approx(-39.0f));
}

TEST_CASE("a kinematic body moves to its new position during the next step and pushes what it meets") {
    Physics physics;
    Rigidbody& platform = physics.body("Platform", {0, 0}, {2, 1});
    platform.setBodyType(BodyType::Kinematic);
    Rigidbody& crate = physics.body("Crate", {1.6f, 0}, {1, 1});
    crate.setGravityScale(0);
    physics.step(2);

    float x = 0.0f;
    physics.script(platform.gameObject(), [&](float dt) {
        x += 3.0f * dt;
        platform.transform().setPosition({x, 0});
    });
    physics.step(60);
    CHECK(positionOf(platform).x == Approx(3.0f));
    CHECK(positionOf(crate).x >= 4.45f);
}

TEST_CASE("a kinematic body keeps moving at its velocity") {
    Physics physics;
    Rigidbody& platform = physics.body("Platform", {0, 0});
    platform.setBodyType(BodyType::Kinematic);
    platform.setVelocity({3, 0});
    platform.setAngularVelocity(90);
    physics.step(60);
    CHECK(positionOf(platform).x == Approx(3.0f).epsilon(0.01));
    CHECK(platform.transform().rotation() == Approx(90.0f).epsilon(0.01));
    CHECK(platform.velocity() == Vec2{3, 0});
}

TEST_CASE("a kinematic body that keeps its local position under a new parent teleports") {
    Physics physics;
    GameObject& far = physics.object("Far", {100, 0});
    Rigidbody& lift = physics.body("Lift", {0, 0});
    lift.setBodyType(BodyType::Kinematic);
    Rigidbody& bystander = physics.body("Bystander", {50, 0});
    bystander.setGravityScale(0);
    physics.step(2);
    REQUIRE(lift.gameObject().setParent(&far, corgi::Keep::Local).ok());
    physics.step(5);
    CHECK(positionOf(lift).x == Approx(100.0f));
    CHECK(positionOf(bystander).x == Approx(50.0f).margin(1e-3));  // was not swept away
}

TEST_CASE("a static collider can be moved, and a sleeping body on it wakes up") {
    Physics physics;
    Rigidbody& crate = physics.body("Crate", {0, 1});
    GameObject& ground = physics.box("Ground", {0, 0}, {4, 1});
    physics.step(300);

    SECTION("by its transform") { ground.transform().setPosition({50, 0}); }
    SECTION("by being disabled") { ground.setActive(false); }
    SECTION("by losing its collider") { REQUIRE(ground.getComponent<BoxCollider>()->destroy().ok()); }
    SECTION("by getting another size") { ground.getComponent<BoxCollider>()->setSize({0.1f, 0.1f}); }
    physics.step(60);
    CHECK(positionOf(crate).y < 0.6f);
}

TEST_CASE("the colliders of child objects belong to the nearest rigidbody") {
    Physics physics;
    GameObject& ground = physics.box("Ground", {0, -0.5f}, {20, 1});
    GameObject& root = physics.object("Root", {0, 3});
    Rigidbody* crate = root.addComponent<Rigidbody>();
    crate->setFixedRotation(true);
    GameObject& foot = physics.box("Foot", {0, -1}, {1, 1}, &root);
    physics.step(200);
    CHECK(positionOf(*crate).y == Approx(1.5f).margin(0.02));

    // A child that moves takes its collider along.
    foot.transform().setPosition({0, -2});
    crate->transform().setPosition({0, 4});
    physics.step(200);
    CHECK(positionOf(*crate).y == Approx(2.5f).margin(0.02));
    CHECK(ground.transform().position() == Vec2{0, -0.5f});
}

TEST_CASE("colliders use the scale of their object") {
    Physics physics;
    physics.box("Ground", {0, -0.5f}, {20, 1});
    Rigidbody& crate = physics.body("Crate", {0, 5});
    crate.transform().setScale({2, 3});
    GameObject& ball = physics.object("Ball", {6, 5});
    ball.addComponent<CircleCollider>()->setRadius(0.5f);
    Rigidbody* ballBody = ball.addComponent<Rigidbody>();
    ball.transform().setScale({1, 2});
    physics.step(300);
    CHECK(positionOf(crate).y == Approx(1.5f).margin(0.02));
    CHECK(positionOf(*ballBody).y == Approx(1.0f).margin(0.02));
}

TEST_CASE("capsules and polygons are solid") {
    Physics physics;
    physics.box("Ground", {0, -0.5f}, {40, 1});
    GameObject& capsule = physics.object("Capsule", {-5, 3});
    capsule.addComponent<CapsuleCollider>()->setSize({3, 1});
    capsule.addComponent<Rigidbody>();
    GameObject& triangle = physics.object("Triangle", {5, 3});
    REQUIRE(triangle.addComponent<PolygonCollider>()->setPoints({{0, 1}, {1, 0}, {-1, 0}}).ok());
    triangle.addComponent<Rigidbody>();
    physics.step(300);
    CHECK(capsule.transform().position().y == Approx(0.5f).margin(0.02));
    CHECK(triangle.transform().position().y == Approx(0.0f).margin(0.02));
}

TEST_CASE("a polygon that is not convex is refused") {
    PolygonCollider polygon;
    CHECK_FALSE(polygon.setPoints({{0, 0}, {2, 0}, {0.5f, 0.5f}, {0, 2}}).ok());
    CHECK_FALSE(polygon.setPoints({{0, 0}, {1, 0}}).ok());
    CHECK_FALSE(polygon.setPoints({{0, 0}, {1, 0}, {2, 0}}).ok());
    CHECK_FALSE(polygon.setPoints(std::vector<Vec2>(9)).ok());
    CHECK(polygon.setPoints({{0, 0}, {0, 1}, {1, 0}}).ok());
}

TEST_CASE("a body slides further with lower friction") {
    const auto distance = [](float friction) {
        Physics physics;
        physics.box("Ground", {0, -0.5f}, {200, 1}).getComponent<BoxCollider>()->setFriction(friction);
        Rigidbody& crate = physics.body("Crate", {0, 0.5f});
        crate.gameObject().getComponent<BoxCollider>()->setFriction(friction);
        crate.setVelocity({5, 0});
        physics.step(120);
        return positionOf(crate).x;
    };
    const float rough = distance(1.0f);
    const float normal = distance(0.6f);
    const float ice = distance(0.0f);
    CHECK(rough < normal);
    CHECK(normal < 0.5f * ice);
    CHECK(ice == Approx(10).epsilon(0.02));
}

TEST_CASE("a body bounces higher with higher restitution") {
    const auto height = [](float restitution) {
        Physics physics;
        physics.box("Ground", {0, -0.5f}, {20, 1});
        Rigidbody& ball = physics.body("Ball", {0, 3});
        ball.gameObject().getComponent<BoxCollider>()->setRestitution(restitution);
        physics.step(60);  // it lands after about 43 steps
        float highest = 0.0f;
        for (int i = 0; i < 60; ++i) {
            physics.step();
            highest = std::max(highest, positionOf(ball).y);
        }
        return highest;
    };
    CHECK(height(0.0f) == Approx(0.5f).margin(0.02));
    CHECK(height(0.5f) > 0.9f);
    CHECK(height(1.0f) > 2.7f);
}

TEST_CASE("a new material acts on what already touches, also on outlines") {
    Physics physics;
    GameObject& ramp = physics.object("Ramp");
    Outline* outline = ramp.addComponent<Outline>();
    // Falls 20 degrees to the right, which is too little to slide with the usual friction.
    outline->set({{{-10, 3.64f}, {-10, -10}, {10, -10}, {10, -3.64f}}});
    Rigidbody& crate = physics.body("Crate", {0, 0.6f});
    crate.transform().setRotation(-20.0f);
    Script& events = physics.script(crate.gameObject());
    physics.step(300);
    events.take();
    const Vec2 resting = positionOf(crate);
    CHECK(resting.x == Approx(0).margin(0.3));

    outline->setFriction(0.0f);
    physics.step(5);
    CHECK(events.take().empty());  // it did not stop touching
    physics.step(55);
    CHECK(positionOf(crate).x > resting.x + 1.0f);
}

TEST_CASE("layers that ignore each other pass through") {
    Physics physics(R"({"layers": ["default", "ghost"], "ignore": [["default", "ghost"]]})");
    physics.box("Ground", {0, -0.5f}, {20, 1});
    Rigidbody& ghost = physics.body("Ghost", {-3, 1});
    ghost.gameObject().getComponent<BoxCollider>()->setLayer("ghost");
    Rigidbody& crate = physics.body("Crate", {3, 1});
    physics.step(120);
    CHECK(positionOf(ghost).y < -5.0f);
    CHECK(positionOf(crate).y == Approx(0.5f).margin(0.02));
}

TEST_CASE("the old name of a renamed layer still leads to it") {
    Physics physics(
        R"({"layers": ["default", "spirit"], "ignore": [["default", "ghost"]], "aliases": {"ghost": "spirit"}})");
    physics.box("Ground", {0, -0.5f}, {20, 1});
    Rigidbody& ghost = physics.body("Ghost", {-3, 1});
    ghost.gameObject().getComponent<BoxCollider>()->setLayer("ghost");
    physics.step(120);
    CHECK(positionOf(ghost).y < -5.0f);
    CHECK(physics.log->count(beagle::Severity::Error) == 0);
}

TEST_CASE("an unknown layer is reported once") {
    Physics physics;
    physics.box("Wall", {0, 0}, {1, 1}).getComponent<BoxCollider>()->setLayer("nope");
    physics.step(5);
    CHECK(physics.log->count(beagle::Severity::Error) == 1);
}

TEST_CASE("invalid physics settings are refused") {
    Physics physics;
    const auto configure = [&](const char* text) {
        BoxerModule module;
        collie::TypeRegistry registry;
        module.registerTypes(registry);
        return module.configure(*collie::parse(text)).ok();
    };
    CHECK(configure("{}"));
    CHECK_FALSE(configure(R"({"layers": []})"));
    CHECK_FALSE(configure(R"({"layers": ["a", "a"]})"));
    CHECK_FALSE(configure(R"({"layers": ["a"], "ignore": [["a", "b"]]})"));
    CHECK_FALSE(configure(R"({"layers": ["a"], "ignore": [["a"]]})"));
    CHECK_FALSE(configure(R"({"layers": ["a", "b"], "aliases": {"a": "b"}})"));
}

TEST_CASE("changing gravity wakes sleeping bodies") {
    Physics physics;
    Rigidbody& crate = physics.body("Crate", {0, 0.5f});
    physics.box("Ground", {0, -0.5f}, {20, 1});
    physics.step(300);

    physics.service().setGravity({0, 10});
    physics.step(30);
    CHECK(positionOf(crate).y > 1.0f);
}

TEST_CASE("setting the gravity that there is already lets bodies sleep") {
    Physics physics;
    physics.body("Crate", {0, 0.5f});
    physics.box("Ground", {0, -0.5f}, {20, 1});
    physics.step(300);
    beagle::Statistics statistics;
    const beagle::StatisticsScope scope(&statistics);

    physics.service().setGravity(physics.service().gravity());
    physics.step(1);
    statistics.endFrame();
    CHECK(statistics.last("boxer/activeBodies") == 0);

    // The body did fall asleep, and another gravity wakes it.
    physics.service().setGravity({0, -5});
    physics.step(1);
    statistics.endFrame();
    CHECK(statistics.last("boxer/activeBodies") == MUTT_DEV);
}

TEST_CASE("physics poses are blended between fixed steps") {
    Physics physics;
    Rigidbody& crate = physics.body("Crate", {0, 0});
    crate.setGravityScale(0);
    crate.setVelocity({6, 0});
    physics.step(3);
    CHECK(positionOf(crate).x == Approx(0.3f));
    CHECK(crate.transform().renderMatrix(0.5f).translation.x == Approx(0.25f));
}

TEST_CASE("outlines are drawn in edit mode, where nothing is simulated") {
    Physics physics("{}", corgi::WorldMode::Edit);
    Rigidbody& crate = physics.body("Crate", {0, 5});
    crate.gameObject().addComponent<CapsuleCollider>();
    crate.gameObject().addComponent<CircleCollider>();
    std::size_t lines = 0;
    struct Counter final : corgi::System {
        explicit Counter(std::size_t& target) : lines(target) {}
        Phase phase() const override { return Phase::Render; }
        bool runsInEditMode() const override { return true; }
        void run(corgi::World& world, const corgi::FrameTime&) override { lines = world.debugDraw().lines().size(); }
        std::size_t& lines;
    };
    physics.world->addSystem<Counter>(lines);

    physics.run(Phase::Render);
    CHECK(lines == 0);
    physics.world->debugDraw().setEnabled("physics", true);
    physics.step(10);
    physics.run(Phase::Render);
    CHECK((lines > 20) == static_cast<bool>(MUTT_DEV));
    CHECK(positionOf(crate) == Vec2{0, 5});
}

TEST_CASE("a body stays behind when its object is too far away for physics") {
    Physics p;
    GameObject& parent = p.object("parent");
    GameObject& child = p.box("child", {1, 0}, {1, 1}, &parent);
    child.addComponent<Rigidbody>()->setBodyType(BodyType::Kinematic);
    GameObject& wall = p.box("wall", {3, 0}, {1, 1}, &parent);
    p.step();

    // Each number is fine, but not the place in the world.
    parent.transform().setScale({1e30f, 1e30f});
    child.transform().setPosition({1e30f, 0});
    wall.transform().setPosition({1e30f, 0});
    p.step(3);

    CHECK(std::ranges::any_of(p.log->messages(), [](const beagle::LogMessage& message) {
        return message.text.find("too far away for physics") != std::string::npos;
    }));
    parent.transform().setScale({1, 1});
    child.transform().setPosition({2, 0});
    wall.transform().setPosition({3, 0});
    p.step();
    CHECK(p.service().overlapPoint({2, 0})->size() == 1);
}

// --- Changes during play -----------------------------------------------------------------------------------------

TEST_CASE("a collider stays solid when its object gets a rigidbody during play") {
    Physics physics;
    physics.box("Ground", {0, -0.5f}, {20, 1});
    GameObject& crate = physics.box("Crate", {0, 3}, {1, 1});
    physics.step(2);

    REQUIRE(crate.addComponent<Rigidbody>());
    physics.step(180);

    CHECK(crate.transform().position().y == Approx(0.5f).margin(0.02));
}

TEST_CASE("a collider stays solid when its rigidbody is disabled, enabled, or destroyed") {
    Physics physics;
    Rigidbody& platform = physics.body("Platform", {0, 0});
    platform.setBodyType(BodyType::Kinematic);
    const auto hits = [&] {
        physics.step(2);
        return physics.service().raycastAll({0, 5}, {0, -5})->size();
    };
    REQUIRE(hits() == 1);

    platform.setEnabled(false);
    CHECK(hits() == 1);
    platform.setEnabled(true);
    CHECK(hits() == 1);
    REQUIRE(platform.destroy().ok());
    physics.run(Phase::Structure);
    CHECK(hits() == 1);
}

TEST_CASE("a collider stays solid when it moves to another rigidbody without changing its place on it") {
    Physics physics;
    Rigidbody& first = physics.body("First", {0, 0});
    Rigidbody& second = physics.body("Second", {10, 0});
    first.setBodyType(BodyType::Kinematic);
    second.setBodyType(BodyType::Kinematic);
    GameObject& part = physics.box("Part", {0, 2}, {1, 1}, &first.gameObject());
    physics.step(2);

    REQUIRE(part.setParent(&second.gameObject(), corgi::Keep::Local).ok());
    physics.step(2);

    CHECK(physics.service().raycast({10, 5}, {10, 1})->has_value());
    CHECK_FALSE(physics.service().raycast({0, 5}, {0, 1})->has_value());
}

TEST_CASE("the mass is spread again when a body loses a collider") {
    Physics physics;
    Rigidbody& body = physics.body("Body", {0, 0});
    body.setGravityScale(0);
    body.gameObject().getComponent<BoxCollider>()->setOffset({-2, 0});
    GameObject& right = physics.box("Right", {2, 0}, {1, 1}, &body.gameObject());
    physics.step(2);

    SECTION("disabled") { right.getComponent<BoxCollider>()->setEnabled(false); }
    SECTION("moved to another body") {
        Rigidbody& other = physics.body("Other", {0, 20});
        other.setGravityScale(0);
        REQUIRE(right.setParent(&other.gameObject()).ok());
    }
    physics.step(2);
    body.applyImpulse({0, 1}, Vec2{-2, 0});

    CHECK(body.angularVelocity() == Approx(0.0f).margin(0.01));
}

TEST_CASE("a body keeps the velocity that it has when its type changes") {
    Physics physics;
    Rigidbody& crate = physics.body("Crate", {0, 5});
    crate.setVelocity({5, 0});
    crate.setAngularVelocity(90);

    SECTION("at rest") {
        physics.box("Ground", {0, -0.5f}, {60, 1});
        crate.setLinearDamping(2);
        physics.step(600);
        REQUIRE(length(crate.velocity()) < 0.01f);
        const Vec2 before = positionOf(crate);

        crate.setBodyType(BodyType::Kinematic);
        physics.step(60);

        CHECK(length(positionOf(crate) - before) < 0.02f);
    }
    SECTION("falling") {
        physics.step(30);
        const Vec2 falling = crate.velocity();
        const float turning = crate.angularVelocity();
        REQUIRE(falling.y < -4.0f);

        crate.setBodyType(BodyType::Kinematic);
        CHECK(crate.velocity() == falling);
        CHECK(crate.angularVelocity() == turning);
        const Vec2 before = positionOf(crate);
        physics.step(60);

        CHECK(positionOf(crate).y - before.y == Approx(falling.y).epsilon(0.01));
    }
    SECTION("a script decides otherwise") {
        physics.step(30);
        crate.setBodyType(BodyType::Kinematic);
        crate.setVelocity({1, 0});
        const Vec2 before = positionOf(crate);
        physics.step(60);

        CHECK(positionOf(crate).x - before.x == Approx(1.0f).epsilon(0.01));
        CHECK(positionOf(crate).y == Approx(before.y));
    }
}
