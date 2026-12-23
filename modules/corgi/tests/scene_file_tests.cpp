#include "mutt/corgi/scene_service.h"
#include "world_fixture.h"

using namespace mutt;
using namespace mutt::corgi;
using namespace mutt::corgi::test;

namespace {
std::string file(const std::string& objects) {
    return "{ \"format\": \"mutt.scene\", \"version\": 1, \"objects\": [" + objects + "] }";
}
std::string loadError(const std::string& objects) {
    Fixture f;
    f.scene().createObject("old");
    const auto result = f.world->loadSceneText(file(objects), "res://bad.scene");
    REQUIRE_FALSE(result.ok());
    // The current scene is kept, and nothing of the new one is left.
    CHECK(f.world->objectCount() == 1);
    CHECK(f.scene().find("old"));
    return result.error().text();
}
}  // namespace

TEST_CASE("references between objects and components survive a round trip") {
    Fixture f;
    Recorder* a = f.add("a");
    Recorder* b = f.add("b", &a->gameObject());
    a->number = 7;
    a->text = "quote \" and ü";
    a->target = b->gameObject().handle();
    a->other = b->handle();
    b->other = a->transform().handle();
    b->list = {a->gameObject().handle(), {}, b->gameObject().handle()};
    b->setEnabled(false);
    b->gameObject().setActive(false);
    b->gameObject().setRunWhilePaused(true);
    b->transform().setPosition({0.1f, -2});
    const std::string saved = writeScene(f.scene()).value();

    REQUIRE(f.world->loadSceneText(saved, "res://a.scene").ok());
    CHECK(writeScene(f.scene()).value() == saved);
    const auto* a2 = f.scene().find("a")->getComponent<Recorder>();
    GameObject* object = f.scene().find("b");
    const auto* b2 = object->getComponent<Recorder>();
    CHECK(a2->number == 7);
    CHECK(a2->text == "quote \" and ü");
    CHECK(f.world->find(a2->target) == object);
    CHECK(f.world->find(a2->other) == b2);
    CHECK(f.world->find(b2->other) == &a2->transform());
    REQUIRE(b2->list.size() == 3);
    CHECK(f.world->find(b2->list[0]) == &a2->gameObject());
    CHECK_FALSE(b2->list[1]);
    CHECK_FALSE(b2->enabled());
    CHECK_FALSE(object->active());
    CHECK(object->runWhilePaused());
    CHECK(object->parent() == &a2->gameObject());
    CHECK(object->transform().position() == Vec2{0.1f, -2});
}

TEST_CASE("a parent with 1,000 children survives a round trip in order") {
    Fixture f;
    GameObject* parent = f.scene().createObject("parent");
    for (int i = 0; i < 1000; ++i) {
        f.scene().createObject("child " + std::to_string(i), parent);
    }
    const std::string saved = writeScene(f.scene()).value();
    REQUIRE(f.world->loadSceneText(saved, "res://a.scene").ok());
    const auto children = f.scene().find("parent")->children();
    REQUIRE(children.size() == 1000);
    CHECK(children[999]->name() == "child 999");
    CHECK(writeScene(f.scene()).value() == saved);
}

TEST_CASE("children may come before their parents in the file") {
    Fixture f;
    REQUIRE(f.world
                ->loadSceneText(file(R"({"id": "0000000000000002", "name": "child", "parent": "0000000000000001"},
                                        {"id": "0000000000000001", "name": "parent"})"),
                                "res://a.scene")
                .ok());
    CHECK(f.scene().find("child")->parent() == f.scene().find("parent"));
    CHECK(f.log->warningCount() == 0);
}

TEST_CASE("unknown components and properties are reported and kept") {
    Fixture f;
    const std::string text = file(
        R"({"id": "0000000000000001", "components": [
             {"id": "0000000000000002", "type": "Jetpack", "enabled": false, "properties": {"fuel": [1, 2]}},
             {"id": "0000000000000003", "type": "Recorder", "properties": {"number": 1, "future": true}}]})");
    REQUIRE(f.world->loadSceneText(text, "res://a.scene").ok());
    CHECK(f.log->contains("unknown type Jetpack"));
    CHECK(f.log->contains("\"future\""));
    f.frame();
    const std::string saved = writeScene(f.scene()).value();
    CHECK(saved.find("\"type\": \"Jetpack\"") != std::string::npos);
    CHECK(saved.find("\"fuel\": [1, 2]") != std::string::npos);
    CHECK(saved.find("\"future\": true") != std::string::npos);
}

TEST_CASE("a reference to something that is not in the file becomes empty and is reported") {
    Fixture f;
    REQUIRE(f.world
                ->loadSceneText(file(R"({"id": "0000000000000001", "name": "a", "components": [
                    {"id": "0000000000000002", "type": "Recorder",
                     "properties": {"target": {"$object": "00000000000000ff"}}}]})"),
                                "res://a.scene")
                .ok());
    CHECK_FALSE(f.scene().find("a")->getComponent<Recorder>()->target);
    CHECK(f.log->contains("Recorder on \"a\" refers to an object that is not in the file"));
}

TEST_CASE("invalid scene files are refused with the reason") {
    CHECK(loadError(R"({"name": "a"})").find("\"id\" must be") != std::string::npos);
    CHECK(loadError(R"({"id": "0000000000000001"}, {"id": "0000000000000001"})").find("two objects") !=
          std::string::npos);
    CHECK(loadError(R"({"id": "0000000000000001", "parent": "0000000000000009"})").find("not in the file") !=
          std::string::npos);
    CHECK(loadError(R"({"id": "0000000000000003"},
                       {"id": "0000000000000001", "parent": "0000000000000002"},
                       {"id": "0000000000000002", "parent": "0000000000000001"})")
              .find("own ancestors") != std::string::npos);
    CHECK(loadError(R"({"id": "0000000000000001", "name": "Hero", "components": [
                          {"id": "0000000000000002", "type": "Recorder", "properties": {"number": "many"}}]})")
              .find("Recorder on \"Hero\"") != std::string::npos);
}

TEST_CASE("prefab instances are checked, and then refused until they are supported") {
    CHECK(loadError(R"({"id": "0000000000000001", "prefab": {"asset": {"path": "res://a.prefab"}, "overrides": [],
                        "added": [], "removed": []}})")
              .find("prefabs are not supported") != std::string::npos);
    CHECK(loadError(R"({"id": "0000000000000001", "prefab": {"overrides": []}})").find("no \"asset\"") !=
          std::string::npos);
    CHECK(loadError(R"({"id": "0000000000000001", "prefab": {"asset": {"path": "res://a.prefab"},
                        "overrides": [{"target": []}]}})")
              .find("\"property\"") != std::string::npos);
}

TEST_CASE("the Scene service can be used through the registry") {
    Fixture f;
    f.add("a");
    auto* service = f.world->service<SceneService>();
    REQUIRE(service);
    const auto* type = f.registry.findByName("Scene");
    const auto found = type->findMethod("find")->call(collie::TypeInfo::pointer(*service), {std::string("a")});
    REQUIRE(found.ok());
    CHECK(found->get<collie::ObjectRef>()->index == f.scene().find("a")->handle().index);
    const auto created =
        type->findMethod("createObject")->call(collie::TypeInfo::pointer(*service), {std::string("b"), *found});
    REQUIRE(created.ok());
    CHECK(f.scene().find("b")->parent() == f.scene().find("a"));
    CHECK_FALSE(service->reload().ok());
}
