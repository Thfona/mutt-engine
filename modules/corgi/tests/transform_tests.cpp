#include <limits>

#include "world_fixture.h"

using namespace mutt;
using namespace mutt::corgi;
using namespace mutt::corgi::test;

namespace {
void checkNear(Vec2 actual, Vec2 expected) {
    CAPTURE(actual.x, actual.y, expected.x, expected.y);
    CHECK(distance(actual, expected) < 1e-4f);
}
}  // namespace

TEST_CASE("world transforms combine three levels of rotation and scale") {
    Fixture f;
    GameObject* a = f.scene().createObject("a");
    GameObject* b = f.scene().createObject("b", a);
    GameObject* c = f.scene().createObject("c", b);
    a->transform().setPosition({10, 0});
    a->transform().setRotation(90);
    b->transform().setPosition({2, 0});
    b->transform().setScale({2, 2});
    c->transform().setPosition({0, 1});
    c->transform().setRotation(-90);
    checkNear(b->transform().worldPosition(), {10, 2});
    checkNear(c->transform().worldPosition(), {8, 2});
    CHECK(std::abs(c->transform().worldRotation()) < 1e-3f);
    checkNear(c->transform().worldScale(), {2, 2});
}

TEST_CASE("a change to a parent is visible at once in its descendants") {
    Fixture f;
    GameObject* a = f.scene().createObject("a");
    GameObject* b = f.scene().createObject("b", a);
    GameObject* c = f.scene().createObject("c", b);
    checkNear(c->transform().worldPosition(), {0, 0});
    a->transform().setPosition({3, 4});
    checkNear(c->transform().worldPosition(), {3, 4});
    b->transform().setPosition({1, 0});
    checkNear(c->transform().worldPosition(), {4, 4});
    checkNear(c->transform().toLocal({5, 4}), {1, 0});
    checkNear(c->transform().toWorld({1, 0}), {5, 4});
}

TEST_CASE("setting a world pose works below a rotated, scaled, and mirrored parent") {
    Fixture f;
    GameObject* parent = f.scene().createObject("parent");
    parent->transform().setPosition({-3, 2});
    parent->transform().setRotation(40);
    parent->transform().setScale({2, 2});
    GameObject* child = f.scene().createObject("child", parent);
    child->transform().setWorldPose({{1, 1}, 25});
    checkNear(child->transform().worldPosition(), {1, 1});
    CHECK(child->transform().worldRotation() == Catch::Approx(25.0f));
}

TEST_CASE("a fixed-step mover and its children are drawn between the last two steps") {
    Fixture f;
    GameObject* mover = f.scene().createObject("mover");
    GameObject* child = f.scene().createObject("child", mover);
    child->transform().setPosition({0, 1});
    mover->transform().setFixedStepMover(true);
    mover->transform().setPosition({1, 0});
    mover->transform().recordFixedPose();
    checkNear(mover->transform().renderMatrix(0.25f).translation, {0.25f, 0});
    checkNear(child->transform().renderMatrix(0.25f).translation, {0.25f, 1});
    // Gameplay code never sees the blended value.
    checkNear(child->transform().worldPosition(), {1, 1});

    mover->transform().teleport({50, 0});
    checkNear(mover->transform().renderMatrix(0.0f).translation, {50, 0});
}

TEST_CASE("a transform refuses numbers that are infinite or undefined") {
    Fixture f;
    GameObject* object = f.scene().createObject("object");
    Transform& transform = object->transform();
    transform.setPosition({1, 2});
    transform.setRotation(30);
    for (const float bad : {std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN()}) {
        transform.setPosition({bad, 0});
        transform.setRotation(bad);
        transform.setScale({1, bad});
        transform.setWorldPose({{0, bad}, 0});
        transform.teleport({bad, bad});
    }
    CHECK(transform.position() == Vec2{1, 2});
    CHECK(transform.rotation() == 30.0f);
    CHECK(transform.scale() == Vec2{1, 1});
}

TEST_CASE("an object whose parents are too large still has a matrix to draw with") {
    Fixture f;
    GameObject* parent = f.scene().createObject("parent");
    GameObject* child = f.scene().createObject("child", parent);
    parent->transform().setScale({1e30f, 1e30f});
    child->transform().setPosition({1e30f, 0});
    child->transform().setFixedStepMover(true);
    child->transform().setPosition({2e30f, 0});
    child->transform().recordFixedPose();
    static_cast<void>(child->transform().renderMatrix(0.5f));
}
