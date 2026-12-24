#include <algorithm>

#include "mutt/corgi/prefab_edit.h"
#include "world_fixture.h"

using namespace mutt;
using namespace mutt::corgi;
using namespace mutt::corgi::test;
using Kind = PrefabDifference::Kind;

namespace {

constexpr const char* tank = R"({"format": "mutt.prefab", "version": 2, "objects": [
  {"id": "00000000000000a1", "name": "Tank", "components": [
    {"id": "00000000000000b1", "type": "Recorder", "properties": {"number": 1, "text": "tank",
      "target": {"$object": "00000000000000a2"}}}]},
  {"id": "00000000000000a2", "name": "Turret", "parent": "00000000000000a1", "transform": {"position": [0, 1]},
   "components": [{"id": "00000000000000b2", "type": "Recorder", "properties": {"number": 2}}]}]})";

// Two tanks and a car, which is an ordinary object.
constexpr const char* sceneText = R"({"format": "mutt.scene", "version": 2, "objects": [
  {"id": "0000000000000001", "name": "First", "prefab": {"asset": {"path": "res://tank.prefab"}}},
  {"id": "0000000000000002", "name": "Second", "prefab": {"asset": {"path": "res://tank.prefab"}}},
  {"id": "0000000000000003", "name": "Car", "transform": {"position": [5, 5]}, "components": [
    {"id": "0000000000000031", "type": "Recorder", "properties": {
      "target": {"$object": "0000000000000004"},
      "other": {"$object": "0000000000000001", "component": "00000000000000b1"}}}]},
  {"id": "0000000000000004", "name": "Wheel", "parent": "0000000000000003", "components": [
    {"id": "0000000000000041", "type": "Recorder", "properties": {
      "other": {"$object": "0000000000000003", "component": "0000000000000031"}}}]}]})";

Recorder& recorder(const GameObject* object) {
    REQUIRE(object);
    auto* component = object->getComponent<Recorder>();
    REQUIRE(component);
    return *component;
}

struct Editing : Fixture {
    Editing() : Fixture(WorldMode::Edit) {
        write("tank.prefab", tank);
        REQUIRE(assets.openIndex(labrador::IndexSource::Scan).ok());
        const auto result = world->loadSceneText(sceneText, "res://test.scene");
        INFO((result.ok() ? "" : result.error().text()));
        REQUIRE(result.ok());
    }
    GameObject* first() { return scene().find("First"); }
    GameObject* second() { return scene().find("Second"); }
    GameObject* car() { return scene().find("Car"); }
    std::string save() {
        const auto text = writeScene(scene());
        INFO((text.ok() ? "" : text.error().text()));
        REQUIRE(text.ok());
        return *text;
    }
    std::vector<PrefabDifference> differences(GameObject* instance) {
        auto found = findDifferences(*instance);
        INFO((found.ok() ? "" : found.error().text()));
        REQUIRE(found.ok());
        return *found;
    }
    void change(Result<std::vector<ObjectChange>> changes) {
        INFO((changes.ok() ? "" : changes.error().text()));
        REQUIRE(changes.ok());
        const auto result = applyChanges(scene(), *changes);
        INFO((result.ok() ? "" : result.error().text()));
        REQUIRE(result.ok());
        clearDeadReferences(scene());
    }
    void changePrefab(const std::string& text) {
        write("tank.prefab", text);
        REQUIRE(assets.reload("res://tank.prefab").ok());
    }
    // Moves the differences into the prefab, and brings the scene up to date.
    AppliedDifferences apply(GameObject* instance, std::vector<PrefabDifference> chosen) {
        auto applied = applyDifferences(*instance, chosen);
        INFO((applied.ok() ? "" : applied.error().text()));
        REQUIRE(applied.ok());
        changePrefab(applied->prefab);
        change(changesToRevert(*instance, applied->applied));
        return *applied;
    }
    // The first instance has one of each kind of difference.
    void changeEverything() {
        recorder(first()).number = 10;
        recorder(first()->findChild("Turret")).setEnabled(false);
        first()->findChild("Turret")->setActive(false);
        first()->findChild("Turret")->addComponent<EarlyRecorder>()->text = "extra";
        GameObject* flag = scene().createObject("Flag", first());
        GameObject* pole = scene().createObject("Pole", flag);
        recorder(first()).target = pole->handle();
        flag->addComponent<Recorder>()->target = first()->handle();
    }
};

}  // namespace

TEST_CASE("the ID of something in a prefab can be found from its ID in an instance") {
    for (int i = 0; i < 100; ++i) {
        const Id64 instance = Id64::random();
        const Id64 id = Id64::random();
        CHECK(idInPrefab(instance, idInInstance(instance, id)) == id);
        CHECK(idInInstance(instance, idInPrefab(instance, id)) == id);
    }
}

TEST_CASE("the differences of an instance name what is different in the scene") {
    Editing f;
    CHECK(f.differences(f.first()).empty());
    f.changeEverything();
    REQUIRE(f.first()->findChild("Turret")->getComponent<Recorder>()->destroy().ok());
    f.world->applyDestruction();

    const auto found = f.differences(f.first());
    const auto count = [&](Kind kind) { return std::ranges::count(found, kind, &PrefabDifference::kind); };
    CHECK(count(Kind::Property) == 3);  // number, target, and active
    CHECK(count(Kind::AddedComponent) == 1);
    CHECK(count(Kind::AddedObject) == 1);
    CHECK(count(Kind::RemovedComponent) == 1);
    const auto number = std::ranges::find(found, std::string("number"), &PrefabDifference::property);
    REQUIRE(number != found.end());
    CHECK(number->object == f.first()->fileId());
    CHECK(number->component == recorder(f.first()).fileId());
    const auto active = std::ranges::find(found, std::string("active"), &PrefabDifference::property);
    REQUIRE(active != found.end());
    CHECK(active->object == f.first()->findChild("Turret")->fileId());
    CHECK_FALSE(active->component);
    const auto flag = std::ranges::find(found, Kind::AddedObject, &PrefabDifference::kind);
    CHECK(flag->object == f.first()->findChild("Flag")->fileId());
    CHECK(flag->name == "Flag");
    const auto removed = std::ranges::find(found, Kind::RemovedComponent, &PrefabDifference::kind);
    CHECK(removed->name == "Recorder");
    CHECK(removed->object == f.first()->findChild("Turret")->fileId());

    f.first()->findChild("Turret")->destroy();
    f.world->applyDestruction();
    const auto after = f.differences(f.first());
    const auto turret = std::ranges::find(after, Kind::RemovedObject, &PrefabDifference::kind);
    REQUIRE(turret != after.end());
    CHECK(turret->name == "Turret");
    CHECK(turret->object == f.first()->fileId());
}

TEST_CASE("reverting one difference keeps the others, and reverting all restores the instance") {
    Editing f;
    const std::string before = f.save();
    f.changeEverything();
    auto found = f.differences(f.first());
    const auto number = std::ranges::find(found, std::string("number"), &PrefabDifference::property);
    const std::vector<PrefabDifference> one{*number};
    const auto* kept = f.first();
    f.change(changesToRevert(*f.first(), one));
    CHECK(f.first() == kept);
    CHECK(recorder(f.first()).number == 1);
    CHECK(f.first()->findChild("Pole"));
    CHECK(f.world->find(recorder(f.first()).target)->name() == "Pole");

    f.change(changesToRevert(*f.first(), f.differences(f.first())));
    CHECK(f.save() == before);
}

TEST_CASE("what was removed from an instance comes back when that is reverted") {
    Editing f;
    const std::string before = f.save();
    const Id64 id = f.first()->findChild("Turret")->fileId();
    f.first()->findChild("Turret")->destroy();
    f.world->applyDestruction();
    REQUIRE(f.differences(f.first()).size() == 1);
    f.change(changesToRevert(*f.first(), f.differences(f.first())));
    CHECK(f.first()->findChild("Turret")->fileId() == id);
    CHECK(f.save() == before);
}

TEST_CASE("applying the differences changes the prefab and every other instance") {
    Editing f;
    f.changeEverything();
    recorder(f.second()).text = "mine";
    const Id64 flag = f.first()->findChild("Flag")->fileId();
    const auto applied = f.apply(f.first(), f.differences(f.first()));
    CHECK(applied.refused.empty());
    CHECK(f.differences(f.first()).empty());
    CHECK(f.first()->findChild("Flag")->fileId() == flag);

    const GameObject* second = f.second();
    CHECK(recorder(second).number == 10);
    CHECK(recorder(second).text == "mine");
    CHECK(f.world->find(recorder(second).target) == second->findChild("Pole"));
    CHECK_FALSE(second->findChild("Turret")->active());
    CHECK_FALSE(recorder(second->findChild("Turret")).enabled());
    CHECK(second->findChild("Turret")->getComponent<EarlyRecorder>()->text == "extra");
    CHECK(f.world->find(recorder(second->findChild("Flag")).target) == second);
    CHECK(f.differences(f.second()).size() == 1);

    // Loading the saved scene gives the same.
    const std::string saved = f.save();
    REQUIRE(f.world->loadSceneText(saved, "").ok());
    CHECK(f.save() == saved);
}

TEST_CASE("applying a removal removes it from the prefab, and references to it become empty") {
    Editing f;
    f.first()->findChild("Turret")->destroy();
    f.world->applyDestruction();
    clearDeadReferences(f.scene());
    std::vector<PrefabDifference> removal = f.differences(f.first());
    std::erase_if(removal, [](const PrefabDifference& item) { return item.kind != Kind::RemovedObject; });
    REQUIRE(removal.size() == 1);
    f.apply(f.first(), removal);
    CHECK_FALSE(f.second()->findChild("Turret"));
    CHECK_FALSE(recorder(f.second()).target);
}

TEST_CASE("a difference that refers to another object of the scene cannot be applied") {
    Editing f;
    recorder(f.first()).target = f.car()->handle();
    recorder(f.first()).number = 7;
    const auto applied = f.apply(f.first(), f.differences(f.first()));
    REQUIRE(applied.refused.size() == 1);
    CHECK(applied.refused.front().property == "target");
    CHECK(f.world->find(recorder(f.first()).target) == f.car());
    CHECK(recorder(f.second()).number == 7);
    CHECK(f.world->find(recorder(f.second()).target) == f.second()->findChild("Turret"));
}

TEST_CASE("an instance follows its prefab when that changes, and keeps its own values") {
    Editing f;
    recorder(f.first()).text = "mine";
    CHECK_FALSE(hasOutdatedInstances(f.scene()));
    std::string changed = tank;
    changed.replace(changed.find("\"number\": 1"), 11, "\"number\": 9");
    changed.replace(changed.find("\"text\": \"tank\""), 14, "\"text\": \"new\"");
    f.changePrefab(changed);
    CHECK(hasOutdatedInstances(f.scene()));
    f.change(changesToUpdate(f.scene()));
    CHECK_FALSE(hasOutdatedInstances(f.scene()));
    CHECK(recorder(f.first()).number == 9);
    CHECK(recorder(f.first()).text == "mine");
    CHECK(recorder(f.second()).text == "new");
}

TEST_CASE("an instance that comes back after its prefab changed still knows its old version") {
    Editing f;
    recorder(f.first()).text = "mine";
    std::vector<ObjectChange> states;
    for (const GameObject* object : {f.first(), f.first()->findChild("Turret")}) {
        const auto data = writeObject(*object);
        REQUIRE(data.ok());
        states.push_back({object->fileId(),
                          ObjectState{object->parent() ? object->parent()->fileId() : Id64{}, 0, *data}});
    }
    f.first()->destroy();
    f.world->applyDestruction();
    std::string changed = tank;
    changed.replace(changed.find("\"number\": 1"), 11, "\"number\": 9");
    f.changePrefab(changed);
    f.change(changesToUpdate(f.scene()));

    f.change(states);
    REQUIRE(f.differences(f.first()).size() == 1);  // only the text
    f.change(changesToUpdate(f.scene()));
    CHECK(recorder(f.first()).number == 9);
    CHECK(recorder(f.first()).text == "mine");
}

TEST_CASE("an object becomes an instance of the prefab that is made from it") {
    Editing f;
    GameObject* car = f.car();
    const auto made = makePrefab(*car);
    REQUIRE(made.ok());
    CHECK(made->cleared == std::vector<std::string>{"Recorder.other on \"Car\""});
    f.write("car.prefab", made->text);
    f.assets.refresh();
    const auto asset = f.assets.load<PrefabAsset>("res://car.prefab");
    REQUIRE(asset);
    REQUIRE(linkToPrefab(*car, asset).ok());

    REQUIRE(car->prefab());
    const auto found = f.differences(car);
    REQUIRE(found.size() == 1);
    CHECK(found.front().property == "other");  // the instance still refers to the tank
    const std::string saved = f.save();
    REQUIRE(f.world->loadSceneText(saved, "").ok());
    CHECK(f.save() == saved);
    car = f.car();
    CHECK(car->transform().position() == Vec2{5, 5});
    CHECK(f.world->find(recorder(car).target) == car->findChild("Wheel"));
    CHECK(car->findChild("Wheel")->fileId() == *Id64::parse("0000000000000004"));

    const auto copy = f.world->instantiate("res://car.prefab");
    REQUIRE(copy.ok());
    CHECK((*copy)->transform().position() == Vec2{});
    CHECK(f.world->find(recorder((*copy)->findChild("Wheel")).other) == &recorder(*copy));
}

TEST_CASE("a prefab cannot be made from an object that contains an instance") {
    Editing f;
    REQUIRE(f.first()->setParent(f.car()).ok());
    const auto made = makePrefab(*f.car());
    REQUIRE_FALSE(made.ok());
    CHECK(made.error().text().find("First") != std::string::npos);
    // The instance itself can be the start of another prefab.
    CHECK(makePrefab(*f.first()).ok());
}

TEST_CASE("an unlinked instance is made of ordinary objects with the same content") {
    Editing f;
    f.changeEverything();
    unlinkFromPrefab(*f.first());
    CHECK_FALSE(f.first()->prefab());
    const std::string saved = f.save();
    f.changePrefab(R"({"format": "mutt.prefab", "version": 2, "objects": [{"id": "00000000000000a1", "components": []}]})");
    REQUIRE(f.world->loadSceneText(saved, "").ok());
    CHECK(f.save() == saved);
    CHECK(recorder(f.first()).number == 10);
    CHECK(f.first()->findChild("Turret"));
    CHECK_FALSE(f.second()->findChild("Turret"));
}

TEST_CASE("a prefab can be opened like a scene, and has the same content after saving") {
    Editing f;
    REQUIRE(f.world->loadPrefabText(tank, "res://tank.prefab").ok());
    Scene& prefab = f.scene();
    CHECK(prefab.objectCount() == 2);
    const auto text = writePrefab(prefab);
    REQUIRE(text.ok());
    REQUIRE(f.world->loadPrefabText(*text, "res://tank.prefab").ok());
    CHECK(*writePrefab(f.scene()) == *text);

    f.scene().createObject("Second root");
    CHECK_FALSE(writePrefab(f.scene()).ok());
}
