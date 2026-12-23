#include <algorithm>
#include <format>

#include "mutt/corgi/scene_edit.h"
#include "mutt/corgi/scene_service.h"
#include "world_fixture.h"

using namespace mutt;
using namespace mutt::corgi;
using namespace mutt::corgi::test;
using Catch::Approx;

namespace {

// A tank with a turret, which has a barrel.
constexpr const char* tank = R"({"format": "mutt.prefab", "version": 1, "objects": [
  {"id": "00000000000000a1", "name": "Tank", "transform": {"position": [100, 100], "scale": [2, 2]}, "components": [
    {"id": "00000000000000b1", "type": "Recorder", "properties": {"number": 1, "text": "tank",
      "target": {"$object": "00000000000000a2"},
      "other": {"$object": "00000000000000a3", "component": "00000000000000b3"}}}]},
  {"id": "00000000000000a2", "name": "Turret", "parent": "00000000000000a1", "transform": {"position": [0, 1]},
   "components": [{"id": "00000000000000b2", "type": "Recorder", "properties": {"number": 2}}]},
  {"id": "00000000000000a3", "name": "Barrel", "parent": "00000000000000a2",
   "components": [{"id": "00000000000000b3", "type": "Recorder", "properties": {"number": 3}}]}]})";

std::string scene(const std::string& objects) {
    return R"({"format": "mutt.scene", "version": 1, "objects": [)" + objects + "]}";
}
// Two tanks. The first has every kind of difference, and the second has none.
const std::string twoTanks = scene(R"(
  {"id": "0000000000000001", "name": "First", "transform": {"position": [1, 0]},
   "prefab": {"asset": {"path": "res://tank.prefab"},
     "overrides": [
       {"target": [], "component": "00000000000000b1", "property": "number", "value": 10},
       {"target": [], "component": "00000000000000b1", "property": "list",
        "value": [{"$object": ["0000000000000002", "00000000000000a2"]}, {"$object": "0000000000000002"}]},
       {"target": [], "property": "scale", "value": [3, 3]},
       {"target": ["00000000000000a2"], "property": "active", "value": false},
       {"target": ["00000000000000a2"], "component": "00000000000000b2", "property": "enabled", "value": false}],
     "added": [
       {"target": ["00000000000000a2"], "component": {"id": "00000000000000c1", "type": "EarlyRecorder",
         "properties": {"text": "extra"}}},
       {"target": [], "object": {"id": "00000000000000d1", "name": "Flag", "components": [],
         "children": [{"id": "00000000000000d2", "name": "Pole", "components": []}]}}],
     "removed": [{"target": ["00000000000000a3"]}]}},
  {"id": "0000000000000002", "name": "Second", "prefab": {"asset": {"path": "res://tank.prefab"}}})");

Recorder& recorder(const GameObject* object) {
    REQUIRE(object);
    auto* component = object->getComponent<Recorder>();
    REQUIRE(component);
    return *component;
}

struct Prefabs : Fixture {
    explicit Prefabs(WorldMode mode = WorldMode::Play) : Fixture(mode) {
        write("tank.prefab", tank);
        REQUIRE(assets.openIndex(labrador::IndexSource::Scan).ok());
    }
    void load(const std::string& text) {
        const auto result = world->loadSceneText(text, "res://test.scene");
        INFO((result.ok() ? "" : result.error().text()));
        REQUIRE(result.ok());
    }
    std::string save() {
        auto text = writeScene(scene());
        INFO((text.ok() ? "" : text.error().text()));
        REQUIRE(text.ok());
        return *text;
    }
    // The first tank refers to its barrel, which it does not have, so every load gives one message.
    void onlyBarrelIsMissing(std::size_t loads) const {
        CHECK(log->count(beagle::Severity::Error) == loads);
        CHECK(log->count(beagle::Severity::Warning) == 0);
        CHECK(log->contains("a reference is left empty: Recorder on \"First\""));
    }
};

}  // namespace

TEST_CASE("an instance has the objects of its prefab with the differences of the instance") {
    Prefabs f;
    f.load(twoTanks);
    f.onlyBarrelIsMissing(1);

    const GameObject* first = f.scene().find("First");
    REQUIRE(first);
    CHECK(first->transform().position() == Vec2{1, 0});
    CHECK(first->transform().scale() == Vec2{3, 3});
    CHECK(recorder(first).number == 10);
    CHECK(recorder(first).text == "tank");
    const GameObject* turret = first->findChild("Turret");
    REQUIRE(turret);
    CHECK_FALSE(turret->active());
    CHECK_FALSE(recorder(turret).enabled());
    CHECK(turret->getComponent<EarlyRecorder>()->text == "extra");
    CHECK_FALSE(first->findChild("Barrel"));
    CHECK(first->findChild("Flag")->findChild("Pole"));

    const GameObject* second = f.scene().find("Second");
    CHECK(second->transform().position() == Vec2{});
    CHECK(second->transform().scale() == Vec2{2, 2});
    CHECK(recorder(second).number == 1);
    CHECK(second->findChild("Barrel"));
    // The link to the prefab is only for the editor.
    CHECK_FALSE(second->prefab());
}

TEST_CASE("references inside an instance stay inside it, and paths reach into others") {
    Prefabs f;
    f.load(twoTanks);
    const GameObject* first = f.scene().find("First");
    const GameObject* second = f.scene().find("Second");
    CHECK(f.world->find(recorder(first).target) == first->findChild("Turret"));
    CHECK(f.world->find(recorder(second).target) == second->findChild("Turret"));
    CHECK(f.world->find(recorder(second).other) == second->findChild("Barrel")->getComponent<Recorder>());
    REQUIRE(recorder(first).list.size() == 2);
    CHECK(f.world->find(recorder(first).list[0]) == second->findChild("Turret"));
    CHECK(f.world->find(recorder(first).list[1]) == second);
}

TEST_CASE("saving a scene keeps instances as instances, with only their differences") {
    Prefabs f(WorldMode::Edit);
    f.load(twoTanks);
    const std::string saved = f.save();
    CHECK(saved.find("\"Barrel\"") == std::string::npos);

    const auto file = collie::parse(saved);
    const collie::Array& objects = *file->asObject()->find("objects")->asArray();
    REQUIRE(objects.size() == 2);
    const collie::Object& first = *objects[0].asObject()->find("prefab")->asObject();
    CHECK(first.find("overrides")->asArray()->size() == 5);
    CHECK(first.find("added")->asArray()->size() == 2);
    CHECK(first.find("removed")->asArray()->size() == 1);
    const collie::Object& second = *objects[1].asObject()->find("prefab")->asObject();
    CHECK(second.find("overrides")->asArray()->empty());
    CHECK(second.find("added")->asArray()->empty());
    CHECK(second.find("removed")->asArray()->empty());

    // The same again, so nothing was lost.
    f.load(saved);
    CHECK(f.save() == saved);
    CHECK(f.world->find(recorder(f.scene().find("First")).list[0]) == f.scene().find("Second")->findChild("Turret"));
    f.onlyBarrelIsMissing(2);
}

TEST_CASE("changes to an instance in the editor become differences") {
    Prefabs f(WorldMode::Edit);
    f.load(scene(R"({"id": "0000000000000001", "name": "A", "prefab": {"asset": {"path": "res://tank.prefab"}}},
                    {"id": "0000000000000002", "name": "Other", "components": []})"));
    GameObject* a = f.scene().find("A");
    REQUIRE(a->prefab());
    GameObject* turret = a->findChild("Turret");
    recorder(turret).number = 0;  // the default, which differs from the prefab
    recorder(turret).target = f.scene().find("Other")->handle();
    recorder(a).target = {};
    turret->setName("Gun");
    REQUIRE(recorder(a->findChild("Barrel")).destroy().ok());
    f.scene().createObject("New", a->findChild("Barrel"));
    recorder(f.scene().find("New")->addComponent<Recorder>() ? f.scene().find("New") : nullptr).target =
        turret->handle();
    f.world->applyDestruction();

    f.load(f.save());

    a = f.scene().find("A");
    REQUIRE(a);
    turret = a->findChild("Gun");
    REQUIRE(turret);
    CHECK(recorder(turret).number == 0);
    CHECK(f.world->find(recorder(turret).target) == f.scene().find("Other"));
    CHECK_FALSE(recorder(a).target);
    CHECK(f.world->find(recorder(a).other) == nullptr);
    CHECK_FALSE(a->findChild("Barrel")->getComponent<Recorder>());
    const GameObject* added = a->findChild("Barrel")->findChild("New");
    REQUIRE(added);
    CHECK(f.world->find(recorder(added).target) == turret);
}

TEST_CASE("a changed prefab updates its instances, except for what they override") {
    Prefabs f(WorldMode::Edit);
    f.load(twoTanks);
    const std::string saved = f.save();
    std::string changed = tank;
    changed.replace(changed.find("\"number\": 1,"), 12, "\"number\": 7,");
    changed.replace(changed.find("\"text\": \"tank\""), 14, "\"text\": \"new!\"");
    f.write("tank.prefab", changed);
    f.assets.refresh();

    // What is open was built from the old version, so this must not turn the changes into differences.
    CHECK(f.save() == saved);

    f.load(saved);
    CHECK(recorder(f.scene().find("First")).number == 10);
    CHECK(recorder(f.scene().find("First")).text == "new!");
    CHECK(recorder(f.scene().find("Second")).number == 7);
}

TEST_CASE("differences for something that the prefab no longer has are ignored, and stay in the file") {
    Prefabs f(WorldMode::Edit);
    f.load(scene(R"({"id": "0000000000000001", "name": "A", "prefab": {"asset": {"path": "res://tank.prefab"},
        "overrides": [{"target": ["00000000000000ff"], "property": "active", "value": false}],
        "added": [{"target": ["00000000000000ff"], "object": {"id": "00000000000000d1", "components": []}}],
        "removed": [{"target": [], "component": "00000000000000ff"}]}})"));
    CHECK(f.log->count(beagle::Severity::Warning) == 3);
    CHECK(f.scene().objectCount() == 3);
    const std::string saved = f.save();
    f.load(saved);
    CHECK(f.save() == saved);
    CHECK(saved.find("00000000000000d1") != std::string::npos);
    CHECK(f.log->count(beagle::Severity::Warning) == 6);
}

TEST_CASE("an instance of a missing prefab is empty, and keeps its entry in the file") {
    Prefabs f(WorldMode::Edit);
    std::string text = twoTanks;
    for (std::size_t at = text.find("tank.prefab"); at != std::string::npos; at = text.find("tank.prefab")) {
        text.replace(at, 11, "gone.prefab");
    }
    f.load(text);
    CHECK(f.scene().objectCount() == 2);
    CHECK(f.log->contains("could not load res://gone.prefab"));
    std::string saved = f.save();

    for (std::size_t at = saved.find("gone.prefab"); at != std::string::npos; at = saved.find("gone.prefab")) {
        saved.replace(at, 11, "tank.prefab");
    }
    f.load(saved);
    CHECK(f.scene().find("First")->findChild("Pole"));
    CHECK(recorder(f.scene().find("First")).number == 10);
}

TEST_CASE("objects and other instances can be placed inside an instance") {
    Prefabs f(WorldMode::Edit);
    f.load(scene(R"(
        {"id": "0000000000000001", "name": "A", "prefab": {"asset": {"path": "res://tank.prefab"}}},
        {"id": "0000000000000002", "name": "B", "parent": ["0000000000000001", "00000000000000a2"],
         "prefab": {"asset": {"path": "res://tank.prefab"}}},
        {"id": "0000000000000003", "name": "C", "parent": "0000000000000002", "components": []})"));
    const GameObject* turret = f.scene().find("A")->findChild("Turret");
    REQUIRE(turret->findChild("B"));
    CHECK(turret->findChild("B")->findChild("C"));

    f.load(f.save());

    turret = f.scene().find("A")->findChild("Turret");
    REQUIRE(turret->findChild("B"));
    CHECK(turret->findChild("B")->findChild("Turret"));
    CHECK(turret->findChild("B")->findChild("C"));
    CHECK(f.scene().objectCount() == 7);
}

TEST_CASE("every object of a scene has its own ID, also in two instances of one prefab") {
    Prefabs f(WorldMode::Edit);
    f.load(twoTanks);
    std::vector<Id64> ids;
    for (const auto& root : f.scene().roots()) {
        forEachInTree(*root, [&](const GameObject& object) { ids.push_back(object.fileId()); });
    }
    std::ranges::sort(ids);
    CHECK(std::ranges::adjacent_find(ids) == ids.end());
}

TEST_CASE("undoing the deletion of an instance restores its link to the prefab") {
    Prefabs f(WorldMode::Edit);
    f.load(twoTanks);
    const std::string before = f.save();
    std::vector<ObjectChange> restore;
    std::vector<ObjectChange> remove;
    const GameObject* first = f.scene().find("First");
    forEachInTree(*const_cast<GameObject*>(first), [&](GameObject& object) {
        std::size_t index = 0;
        const auto siblings = object.parent() ? object.parent()->children() : f.scene().roots();
        while (siblings[index].get() != &object) {
            ++index;
        }
        restore.push_back({object.fileId(), ObjectState{object.parent() ? object.parent()->fileId() : Id64{}, index,
                                                        *writeObject(object)}});
        remove.push_back({object.fileId(), std::nullopt});
    });

    REQUIRE(applyChanges(f.scene(), remove).ok());
    CHECK(f.scene().roots().size() == 1);
    REQUIRE(applyChanges(f.scene(), restore).ok());

    // The reference in the other direction was emptied, so only the instance itself is compared.
    CHECK(f.scene().find("First")->prefab());
    CHECK(f.save() == before);
}

TEST_CASE("an instance can be created during play") {
    Prefabs f;
    GameObject* parent = f.scene().createObject("Parent");
    parent->transform().setPosition({10, 0});

    const auto created = f.world->instantiate(
        "res://tank.prefab", {.position = {1, 2}, .rotation = 90, .parent = parent, .name = "Mine"});

    REQUIRE(created.ok());
    GameObject* object = *created;
    CHECK(object->name() == "Mine");
    CHECK(object->transform().worldPosition() == Vec2{11, 2});
    CHECK(object->transform().rotation() == Approx(90));
    CHECK(object->transform().scale() == Vec2{2, 2});
    CHECK(f.take().empty());  // properties can still be set
    recorder(object).number = 5;
    f.frame();
    CHECK(f.take() == Lines{"Mine OnCreate", "Turret OnCreate", "Barrel OnCreate", "Mine OnEnable", "Turret OnEnable",
                            "Barrel OnEnable"});
    CHECK(f.world->find(recorder(object).target) == object->findChild("Turret"));

    const auto other = f.world->instantiate("res://tank.prefab");
    REQUIRE(other.ok());
    CHECK((*other)->transform().position() == Vec2{});
    CHECK((*other)->name() == "Tank");
    CHECK_FALSE(f.world->instantiate("res://missing.prefab").ok());
}

TEST_CASE("a prefab with two roots or another prefab inside is refused") {
    Prefabs f;
    f.write("two.prefab", R"({"format": "mutt.prefab", "version": 1, "objects": [
        {"id": "0000000000000001"}, {"id": "0000000000000002"}]})");
    f.write("nested.prefab", R"({"format": "mutt.prefab", "version": 1, "objects": [
        {"id": "0000000000000001"}, {"id": "0000000000000002", "parent": "0000000000000001",
         "prefab": {"asset": {"path": "res://tank.prefab"}}}]})");
    REQUIRE(f.assets.openIndex(labrador::IndexSource::Scan).ok());
    CHECK_FALSE(f.world->instantiate("res://two.prefab").ok());
    CHECK(f.log->contains("must have one object without a parent, but this one has 2"));
    CHECK_FALSE(f.world->instantiate("res://nested.prefab").ok());
    CHECK(f.log->contains("contains another prefab"));
}

TEST_CASE("a malformed instance is an error that names the object") {
    Prefabs f;
    const auto error = [&](const std::string& prefab) {
        const auto result = f.world->loadSceneText(
            scene(R"({"id": "0000000000000001", "name": "Hero", "prefab": )" + prefab + "}"), "res://test.scene");
        REQUIRE_FALSE(result.ok());
        return result.error().text();
    };
    CHECK(error(R"({"overrides": []})").find("has no \"asset\"") != std::string::npos);
    CHECK(error(R"({"asset": {"path": "res://tank.prefab"}, "overrides": [{"target": []}]})")
              .find("object 1 (\"Hero\")") != std::string::npos);
    CHECK(error(R"({"asset": {"path": "res://tank.prefab"}, "removed": [{"target": []}]})").find("root") !=
          std::string::npos);
}

TEST_CASE("prefabs that create each other can be loaded") {
    Prefabs f;
    f.write("a.prefab", R"({"format": "mutt.prefab", "version": 1, "objects": [{"id": "0000000000000001", "components": [
        {"id": "0000000000000002", "type": "Unknown", "properties": {"next": {"path": "res://b.prefab"}}}]}]})");
    f.write("b.prefab", R"({"format": "mutt.prefab", "version": 1, "objects": [{"id": "0000000000000001", "components": [
        {"id": "0000000000000002", "type": "Unknown", "properties": {"next": {"path": "res://a.prefab"},
          "own": {"path": "res://b.prefab"}}}]}]})");
    REQUIRE(f.assets.openIndex(labrador::IndexSource::Scan).ok());
    {
        const auto a = f.assets.load<PrefabAsset>("res://a.prefab");
        REQUIRE(a);
        CHECK(f.assets.loadedCount() == 2);
    }
    f.assets.collect();
    CHECK(f.assets.loadedCount() == 0);

    const std::vector<std::string> paths{"res://b.prefab"};
    const auto load = f.assets.loadAsync(paths);
    for (int i = 0; i < 20; ++i) {
        f.assets.updateLoading();
    }
    CHECK(load->isReady());
    CHECK(f.assets.loadedCount() == 2);
    CHECK(f.log->count(beagle::Severity::Error) == 0);
}
