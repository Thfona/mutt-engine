#include "world_fixture.h"

using namespace mutt;
using namespace mutt::corgi;
using namespace mutt::corgi::test;

TEST_CASE("an object cannot become a child of itself or of its descendant") {
    Fixture f;
    GameObject* a = f.scene().createObject("a");
    GameObject* b = f.scene().createObject("b", a);
    GameObject* c = f.scene().createObject("c", b);
    CHECK_FALSE(a->setParent(a).ok());
    CHECK_FALSE(a->setParent(c).ok());
    CHECK(a->parent() == nullptr);
    CHECK(c->isDescendantOf(*a));
}

TEST_CASE("reparenting keeps the world transform and the chosen position among siblings") {
    Fixture f;
    GameObject* parent = f.scene().createObject("parent");
    parent->transform().setPosition({5, 1});
    parent->transform().setRotation(30);
    parent->transform().setScale({2, 2});
    f.scene().createObject("first", parent);
    GameObject* child = f.scene().createObject("child");
    child->transform().setPosition({1, 2});
    child->transform().setRotation(10);

    REQUIRE(child->setParent(parent, Keep::World, 0).ok());
    CHECK(parent->children()[0].get() == child);
    CHECK(child->transform().worldPosition().x == Catch::Approx(1.0f));
    CHECK(child->transform().worldPosition().y == Catch::Approx(2.0f));
    CHECK(child->transform().worldRotation() == Catch::Approx(10.0f));
    CHECK(child->transform().worldScale().x == Catch::Approx(1.0f));

    REQUIRE(child->setParent(nullptr, Keep::Local).ok());
    CHECK(child->transform().scale().x == Catch::Approx(0.5f));
    CHECK(f.scene().roots().size() == 2);
}

TEST_CASE("reparenting under an inactive parent disables the object") {
    Fixture f;
    GameObject* inactive = f.scene().createObject("inactive");
    inactive->setActive(false);
    Recorder* a = f.add("a");
    f.frame();
    f.take();
    REQUIRE(a->gameObject().setParent(inactive).ok());
    CHECK(f.take() == Lines{"a OnDisable"});
}

TEST_CASE("components are found by base type, in the order they were added") {
    Fixture f;
    GameObject* object = f.scene().createObject("a");
    auto* early = object->addComponent<EarlyRecorder>();
    object->addComponent<Recorder>();
    CHECK(object->getComponent<Recorder>() == early);
    CHECK(object->getComponents<Recorder>().size() == 2);
    CHECK(object->getComponent(*f.registry.findByName("Recorder")) == early);
    CHECK_FALSE(object->addComponent(*f.registry.findByName("Transform")).ok());
}

TEST_CASE("objects are found by name in tree order") {
    Fixture f;
    GameObject* a = f.scene().createObject("a");
    GameObject* nested = f.scene().createObject("x", a);
    f.scene().createObject("x");
    CHECK(f.scene().find("x") == nested);
    CHECK(f.scene().findAll("x").size() == 2);
    CHECK(f.scene().find("y") == nullptr);
    CHECK(a->findChild("x") == nested);
}
