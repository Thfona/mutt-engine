#include <algorithm>

#include "mutt/corgi/scene_service.h"
#include "world_fixture.h"

using namespace mutt;
using namespace mutt::corgi;
using namespace mutt::corgi::test;

namespace {

constexpr const char* first = R"({"format": "mutt.scene", "version": 1, "objects": [
  {"id": "0000000000000001", "name": "Music", "persistent": true, "components": [
    {"id": "00000000000000a1", "type": "Recorder", "properties": {"target": {"$object": "0000000000000003"}}}]},
  {"id": "0000000000000002", "name": "Player", "parent": "0000000000000001", "components": [
    {"id": "00000000000000a2", "type": "Recorder"}]},
  {"id": "0000000000000003", "name": "Door", "components": [
    {"id": "00000000000000a3", "type": "Recorder", "properties": {"target": {"$object": "0000000000000002"}}}]}]})";
constexpr const char* second = R"({"format": "mutt.scene", "version": 1, "objects": [
  {"id": "0000000000000001", "name": "Boss", "components": [{"id": "00000000000000a1", "type": "Recorder"}]}]})";

void load(Fixture& f, const char* text, const std::string& path) {
    REQUIRE(f.world->loadSceneText(text, path).ok());
    f.frame();
}

}  // namespace

TEST_CASE("a persistent object and its descendants go on when the scene changes") {
    Fixture f;
    load(f, first, "res://first.scene");
    const Handle<GameObject> music = f.scene().find("Music")->handle();
    const Handle<GameObject> player = f.scene().find("Player")->handle();
    f.take();

    load(f, second, "res://second.scene");

    CHECK(f.take() == Lines{"Door OnDisable", "Door OnDestroy", "Boss OnCreate", "Boss OnEnable", "Boss OnStart",
                            "Music OnFixedUpdate", "Player OnFixedUpdate", "Boss OnFixedUpdate", "Music OnUpdate",
                            "Player OnUpdate", "Boss OnUpdate"});
    REQUIRE(f.world->find(music));
    REQUIRE(f.world->find(player));
    CHECK(&f.world->find(player)->scene() == &f.scene());
    CHECK(f.scene().find("Player") == f.world->find(player));
    // The door belonged to the old scene.
    CHECK_FALSE(f.world->find(f.world->find(music)->getComponent<Recorder>()->target));
}

TEST_CASE("returning to a scene does not create a second copy of its persistent object") {
    Fixture f;
    load(f, first, "res://first.scene");
    const Handle<GameObject> player = f.scene().find("Player")->handle();
    load(f, second, "res://second.scene");

    load(f, first, "res://first.scene");

    CHECK(f.scene().findAll("Music").size() == 1);
    CHECK(f.scene().findAll("Player").size() == 1);
    CHECK(f.scene().roots().size() == 2);
    // What the scene says about it means the one that is there already.
    CHECK(f.scene().find("Door")->getComponent<Recorder>()->target == player);

    f.scene().find("Music")->destroy();
    f.frame();
    load(f, second, "res://second.scene");
    load(f, first, "res://first.scene");
    CHECK(f.scene().findAll("Music").size() == 1);
    CHECK(f.scene().find("Player")->handle() != player);
}

TEST_CASE("another scene can use the same IDs as a persistent object") {
    Fixture f;
    load(f, first, "res://first.scene");
    load(f, second, "res://second.scene");
    CHECK(f.scene().find("Boss"));
    CHECK(f.scene().find("Music"));
}

TEST_CASE("only objects at the top level can be persistent") {
    Fixture f;
    GameObject* parent = f.scene().createObject("Parent");
    GameObject* child = f.scene().createObject("Child", parent);
    CHECK_FALSE(child->setPersistent(true).ok());
    CHECK_FALSE(child->persistent());

    GameObject* other = f.scene().createObject("Other");
    REQUIRE(other->setPersistent(true).ok());
    REQUIRE(other->setParent(parent).ok());
    CHECK_FALSE(other->persistent());
    CHECK(f.log->contains("no longer persistent"));

    const auto result = f.world->loadSceneText(R"({"format": "mutt.scene", "version": 1, "objects": [
        {"id": "0000000000000001"}, {"id": "0000000000000002", "parent": "0000000000000001", "persistent": true}]})",
                                               "res://bad.scene");
    CHECK_FALSE(result.ok());
}

TEST_CASE("the editor saves the setting, and replaces persistent objects like others") {
    Fixture f(WorldMode::Edit);
    REQUIRE(f.world->loadSceneText(first, "res://first.scene").ok());
    CHECK(f.scene().find("Music")->persistent());
    const auto saved = writeScene(f.scene());
    REQUIRE(saved.ok());
    CHECK(saved->find("\"persistent\": true") != std::string::npos);
    REQUIRE(f.world->loadSceneText(second, "res://second.scene").ok());
    CHECK_FALSE(f.scene().find("Music"));
}

TEST_CASE("a persistent object that is destroyed in the same frame as the scene changes is gone") {
    Fixture f;
    load(f, first, "res://first.scene");
    f.write("second.scene", second);
    REQUIRE(f.assets.openIndex(labrador::IndexSource::Scan).ok());
    f.scene().find("Music")->destroy();
    f.world->requestScene("res://second.scene");
    f.frame();
    CHECK(f.scene().find("Boss"));
    CHECK(f.world->objectCount() == 1);
}

TEST_CASE("a persistent object can receive components and children while the scene changes") {
    Fixture f;
    load(f, first, "res://first.scene");
    GameObject* music = f.scene().find("Music");
    f.scene().find("Door")->getComponent<Recorder>()->hook = [&](const std::string& callback) {
        if (callback == "OnDestroy") {
            music->addComponent<EarlyRecorder>();
            music->scene().createObject("Speaker", music)->addComponent<Recorder>();
        }
    };
    f.take();

    load(f, second, "res://second.scene");
    f.take();
    f.frame();

    const Lines calls = f.take();
    CHECK(std::ranges::count(calls, "Music OnUpdate") == 2);
    CHECK(std::ranges::count(calls, "Speaker OnUpdate") == 1);
    int found = 0;
    f.world->each<EarlyRecorder>([&](EarlyRecorder&) { ++found; });
    CHECK(found == 1);
}
