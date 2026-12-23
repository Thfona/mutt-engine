#include "physics_fixture.h"

using namespace mutt;
using namespace mutt::boxer;
using namespace mutt::boxer::test;
using Lines = std::vector<std::string>;

TEST_CASE("both objects and the world receive collision events") {
    Physics physics;
    Rigidbody& crate = physics.body("Crate", {0, 1});
    GameObject& ground = physics.box("Ground", {0, -0.5f}, {20, 1});
    Script& crateScript = physics.script(crate.gameObject());
    Script& groundScript = physics.script(ground);
    int worldEvents = 0;
    physics.world->events().subscribe<CollisionBegin>(crateScript, [&](const CollisionBegin&) { ++worldEvents; });

    physics.step(60);
    CHECK(crateScript.take() == Lines{"CollisionBegin Ground"});
    CHECK(groundScript.take() == Lines{"CollisionBegin Crate"});
    CHECK(worldEvents == 1);
    REQUIRE(crateScript.collisions.size() == 1);
    const CollisionBegin& begin = crateScript.collisions[0];
    CHECK(begin.normal.y == Approx(1.0f));
    CHECK(begin.point.y == Approx(0.0f).margin(0.05));
    CHECK(begin.selfCollider == crate.gameObject().getComponent<BoxCollider>()->handle());
    CHECK(begin.otherCollider == ground.getComponent<BoxCollider>()->handle());
    CHECK(groundScript.collisions[0].normal.y == Approx(-1.0f));

    crate.transform().setPosition({0, 50});
    physics.step(1);
    CHECK(crateScript.take() == Lines{"CollisionEnd Ground"});
    CHECK(groundScript.take() == Lines{"CollisionEnd Crate"});
}

TEST_CASE("a trigger reports entry and exit without affecting movement") {
    Physics physics;
    Rigidbody& crate = physics.body("Crate", {-3, 0});
    crate.setGravityScale(0);
    crate.setVelocity({6, 0});
    GameObject& zone = physics.box("Zone", {0, 0}, {2, 2});
    zone.getComponent<BoxCollider>()->setTrigger(true);
    Script& crateScript = physics.script(crate.gameObject());
    Script& zoneScript = physics.script(zone);

    physics.step(30);
    CHECK(crateScript.take() == Lines{"TriggerBegin Zone"});
    CHECK(zoneScript.take() == Lines{"TriggerBegin Crate"});
    physics.step(30);
    CHECK(crateScript.take() == Lines{"TriggerEnd Zone"});
    CHECK(zoneScript.take() == Lines{"TriggerEnd Crate"});
    CHECK(positionOf(crate).x == Approx(3.0f).epsilon(0.01));
}

TEST_CASE("two overlapping triggers report each other once") {
    Physics physics;
    GameObject& a = physics.box("A", {0, 0}, {1, 1});
    GameObject& b = physics.box("B", {0.5f, 0}, {1, 1});
    a.getComponent<BoxCollider>()->setTrigger(true);
    b.getComponent<BoxCollider>()->setTrigger(true);
    Script& script = physics.script(a);
    physics.step(3);
    CHECK(script.take() == Lines{"TriggerBegin B"});
    b.transform().setPosition({10, 0});
    physics.step(3);
    CHECK(script.take() == Lines{"TriggerEnd B"});
}

TEST_CASE("destroying an object ends its collisions") {
    Physics physics;
    Rigidbody& crate = physics.body("Crate", {0, 0.5f});
    physics.box("Ground", {0, -0.5f}, {20, 1});
    GameObject& zone = physics.box("Zone", {0, 0.5f}, {2, 0.8f});
    zone.getComponent<BoxCollider>()->setTrigger(true);
    Script& zoneScript = physics.script(zone);
    physics.step(10);
    CHECK(zoneScript.take() == Lines{"TriggerBegin Crate"});

    crate.gameObject().destroy();
    physics.step(3);
    CHECK(zoneScript.take() == Lines{"TriggerEnd gone"});
}

TEST_CASE("several shapes of one collider cause one event") {
    Physics physics;
    GameObject& ground = physics.object("Ground");
    // The body stands on two edges of the outline at the same time.
    ground.addComponent<Outline>()->set({{{-10, -1}, {10, -1}, {10, 0}, {0, 0}, {-10, 0}}});
    Rigidbody& crate = physics.body("Crate", {0, 0.6f}, {2, 1});
    Script& script = physics.script(crate.gameObject());
    physics.step(60);
    CHECK(script.take() == Lines{"CollisionBegin Ground"});

    // An outline that changes elsewhere does not disturb the contact.
    ground.getComponent<Outline>()->set(
        {{{-10, -1}, {10, -1}, {10, 0}, {0, 0}, {-10, 0}}, {{20, 0}, {21, 0}, {21, 1}, {20, 1}}});
    physics.step(5);
    CHECK(script.take().empty());
}

TEST_CASE("a handler may destroy both objects") {
    Physics physics;
    Rigidbody& a = physics.body("A", {0, 2});
    GameObject& b = physics.box("B", {0, 0}, {4, 1});
    Script& script = physics.script(a.gameObject());
    script.world().events().subscribe<CollisionBegin>(script, [&](const CollisionBegin&) {
        a.gameObject().destroy();
        b.destroy();
    });
    physics.step(60);
    physics.step(5);
    CHECK(physics.world->scene().find("A") == nullptr);
}
