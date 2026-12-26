#include "mutt/corgi/scene_service.h"

#include <catch2/generators/catch_generators.hpp>
#include <utility>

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

TEST_CASE("adding a component first adds everything that it needs") {
    Fixture f;
    GameObject* object = f.scene().createObject("a");
    SECTION("by type") { object->addComponent<Dependent>(); }
    SECTION("by registered type") { REQUIRE(object->addComponent(*f.registry.findByName("Dependent")).ok()); }
    const auto all = object->allComponents();
    REQUIRE(all.size() == 4);
    CHECK(all[1]->typeName() == "Recorder");
    CHECK(all[2]->typeName() == "Middle");
    CHECK(all[3]->typeName() == "Dependent");
}

TEST_CASE("a derived type satisfies a requirement") {
    Fixture f;
    GameObject* object = f.scene().createObject("a");
    object->addComponent<EarlyRecorder>();
    object->addComponent<Middle>();
    CHECK(object->allComponents().size() == 3);
}

TEST_CASE("a component that another one needs cannot be removed") {
    Fixture f;
    GameObject* object = f.scene().createObject("a");
    object->addComponent<Middle>();
    auto* recorder = object->getComponent<Recorder>();
    const auto refused = recorder->destroy();
    REQUIRE_FALSE(refused.ok());
    CHECK(refused.error().message().find("Recorder") != std::string::npos);
    CHECK(refused.error().message().find("Middle") != std::string::npos);
    CHECK_FALSE(recorder->isDestroyed());

    SECTION("unless there is another one") {
        object->addComponent<EarlyRecorder>();
        CHECK(recorder->destroy().ok());
    }
    SECTION("unless the one that needs it goes first") {
        REQUIRE(object->getComponent<Middle>()->destroy().ok());
        CHECK(recorder->destroy().ok());
    }
    SECTION("but the whole object can") {
        object->destroy();
        f.frame();
        CHECK(f.world->objectCount() == 0);
    }
}

TEST_CASE("a scene file without a required component still loads") {
    Fixture f;
    REQUIRE(f.world
                ->loadSceneText(R"({"format": "mutt.scene", "version": 1, "objects": [
                    {"id": "0000000000000001", "name": "a", "components": [
                      {"id": "00000000000000a1", "type": "Dependent"}]}]})",
                                "res://a.scene")
                .ok());
    const GameObject* object = f.scene().find("a");
    CHECK(object->getComponent<Recorder>());
    CHECK(object->getComponent<Middle>());
    CHECK(f.log->contains("the Dependent of \"a\" needs a Recorder, which is not in the file. It was added"));
}

TEST_CASE("a required component may come later in a scene file") {
    Fixture f;
    REQUIRE(f.world
                ->loadSceneText(R"({"format": "mutt.scene", "version": 1, "objects": [
                    {"id": "0000000000000001", "name": "a", "components": [
                      {"id": "00000000000000a1", "type": "Middle"},
                      {"id": "00000000000000a2", "type": "Recorder"}]}]})",
                                "res://a.scene")
                .ok());
    CHECK(f.scene().find("a")->allComponents().size() == 3);
    CHECK(f.log->warningCount() == 0);
}

TEST_CASE("objects cannot be inside each other without a limit") {
    Fixture f;
    const auto& scenes = *f.world->service<SceneService>();
    Handle<GameObject> last;
    for (int i = 0; i < maximumLevels; ++i) {
        const auto created = scenes.createObject("link", last, nullptr);
        REQUIRE(created.ok());
        last = *created;
    }
    GameObject* pair = f.scene().createObject("pair");
    f.scene().createObject("inner", pair);
    GameObject* end = f.world->find(last);

    CHECK_FALSE(scenes.createObject("one more", last, nullptr).ok());
    CHECK_FALSE(pair->setParent(end).ok());
    CHECK_FALSE(pair->setParent(end->parent()).ok());
    CHECK(pair->setParent(end->parent()->parent()).ok());
}

TEST_CASE("an object that is being destroyed cannot leave its parent") {
    Fixture f;
    GameObject* parent = f.scene().createObject("Rocket");
    const Handle<GameObject> smoke = f.add("Smoke", parent)->gameObject().handle();
    f.frame();

    parent->destroy();
    CHECK_FALSE(f.world->find(smoke)->setParent(nullptr).ok());
    f.frame();

    CHECK_FALSE(f.world->find(smoke));
    CHECK(f.world->objectCount() == 0);
}

TEST_CASE("an object that is mirrored stays upright when its parent changes") {
    Fixture f;
    GameObject* parent = f.scene().createObject("Cart");
    parent->transform().setPosition({5, 1});
    parent->transform().setRotation(30);
    GameObject* child = f.scene().createObject("Dog");
    const Vec2 scale = GENERATE(Vec2{-1, 1}, Vec2{1, -1}, Vec2{-2, -3}, Vec2{1, 1});
    const float mirrored = GENERATE(1.0f, -1.0f);
    parent->transform().setScale({mirrored, 1});
    child->transform().setScale(scale);
    child->transform().setRotation(20);

    REQUIRE(child->setParent(parent).ok());
    REQUIRE(child->setParent(nullptr).ok());

    CHECK(child->transform().rotation() == Catch::Approx(20).margin(1e-3));
    CHECK(child->transform().scale().x == Catch::Approx(scale.x));
    CHECK(child->transform().scale().y == Catch::Approx(scale.y));
}

TEST_CASE("the revision of a tree changes only with what happens in it") {
    Fixture f;
    GameObject* menu = f.scene().createObject("Menu");
    GameObject* button = f.scene().createObject("Button", menu);
    Recorder* label = f.add("Label", button);
    GameObject* other = f.scene().createObject("Other");
    f.frame();
    std::uint64_t last = button->treeRevision();
    const auto changed = [&] { return std::exchange(last, button->treeRevision()) != last; };

    Recorder* bullet = f.add("Bullet");
    f.frame();
    bullet->gameObject().destroy();
    f.frame();
    CHECK_FALSE(changed());

    label->setEnabled(false);
    CHECK(changed());
    label->gameObject().setActive(false);
    label->setEnabled(true);
    label->gameObject().setActive(true);
    CHECK(changed());
    f.add("Icon", button);
    CHECK(changed());
    REQUIRE(label->gameObject().setParent(button, Keep::Local, 1).ok());
    CHECK(changed());
    REQUIRE(menu->setParent(other).ok());
    CHECK(changed());
    REQUIRE(menu->setParent(nullptr).ok());
    CHECK(changed());
    label->gameObject().destroy();
    f.frame();
    CHECK(changed());
    REQUIRE(button->setParent(nullptr).ok());
    CHECK(changed());
    f.frame();
    CHECK_FALSE(changed());
}
