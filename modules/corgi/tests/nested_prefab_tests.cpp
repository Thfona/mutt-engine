#include <algorithm>
#include <format>

#include "mutt/corgi/prefab_edit.h"
#include "world_fixture.h"

using namespace mutt;
using namespace mutt::corgi;
using namespace mutt::corgi::test;

namespace {

using Kind = PrefabDifference::Kind;

std::string file(const std::string& format, const std::string& objects) {
    return std::format(R"({{"format": "mutt.{}", "version": 1, "objects": [{}]}})", format, objects);
}
std::string prefab(const std::string& objects) { return file("prefab", objects); }
std::string instance(const std::string& id, const std::string& name, const std::string& path,
                     const std::string& more = "", const std::string& parent = "") {
    return std::format(R"({{"id": "00000000000000{}", "name": "{}", {} "prefab": {{"asset": {{"path": "res://{}.prefab"}}{}}}}})",
                       id, name, parent.empty() ? "" : std::format(R"("parent": "00000000000000{}",)", parent), path, more);
}

// A lamp has a bulb. A room has two lamps, one of them changed. A house has a room, which it changes again.
const std::string lamp = prefab(R"(
  {"id": "00000000000000a1", "name": "Lamp", "components": [
    {"id": "00000000000000b1", "type": "Recorder", "properties": {"number": 1, "text": "lamp",
      "target": {"$object": "00000000000000a2"}}}]},
  {"id": "00000000000000a2", "name": "Bulb", "parent": "00000000000000a1", "components": [
    {"id": "00000000000000b2", "type": "Recorder", "properties": {"number": 2}}]})");
const std::string room = prefab(R"(
  {"id": "00000000000000c1", "name": "Room", "components": [
    {"id": "00000000000000d1", "type": "Recorder", "properties": {
      "target": {"$object": ["00000000000000c2", "00000000000000a2"]},
      "other": {"$object": ["00000000000000c2", "00000000000000a2"], "component": "00000000000000b2"},
      "list": [{"$object": "00000000000000c3"}]}}]},)" +
    instance("c2", "Left", "lamp", R"(, "overrides": [
        {"target": [], "component": "00000000000000b1", "property": "number", "value": 10},
        {"target": ["00000000000000a2"], "component": "00000000000000b2", "property": "number", "value": 20}],
      "added": [{"target": ["00000000000000a2"], "object": {"id": "00000000000000e1", "name": "Moth", "components": [
        {"id": "00000000000000e2", "type": "Recorder", "properties": {"target": {"$object": "00000000000000c1"}}}]}}])", "c1") +
    "," + instance("c3", "Right", "lamp", "", "c1"));
const std::string house = prefab(R"({"id": "00000000000000f1", "name": "House", "components": []},)" +
    instance("f2", "Hall", "room", R"(, "overrides": [
        {"target": ["00000000000000c2", "00000000000000a2"], "component": "00000000000000b2", "property": "number", "value": 200},
        {"target": ["00000000000000c3"], "property": "position", "value": [7, 0]}])", "f1"));
const std::string street = file("scene", instance("11", "First", "house", R"(, "overrides": [
        {"target": ["00000000000000f2", "00000000000000c3", "00000000000000a2"], "component": "00000000000000b2",
         "property": "number", "value": 2000}])") + "," + instance("12", "Second", "house"));

struct Nested : Fixture {
    Lines expected;  // what messages may say

    explicit Nested(WorldMode mode = WorldMode::Edit) : Fixture(mode) {
        write("lamp.prefab", lamp);
        write("room.prefab", room);
        write("house.prefab", house);
        REQUIRE(assets.openIndex(labrador::IndexSource::Scan).ok());
        load(street);
        CHECK(log->count(beagle::Severity::Warning) == 0);
        CHECK(log->count(beagle::Severity::Error) == 0);
    }
    void load(const std::string& text) {
        const auto result = world->loadSceneText(text, "res://test.scene");
        INFO((result.ok() ? "" : result.error().text()));
        REQUIRE(result.ok());
    }
    std::string save() {
        const auto text = writeScene(scene());
        INFO((text.ok() ? "" : text.error().text()));
        REQUIRE(text.ok());
        return *text;
    }
    GameObject* find(std::initializer_list<const char*> path) {
        GameObject* object = scene().find(*path.begin());
        for (auto it = path.begin() + 1; it != path.end() && object; ++it) {
            object = object->findChild(*it);
        }
        INFO(*(path.end() - 1));
        REQUIRE(object);
        return object;
    }
    Recorder& recorder(std::initializer_list<const char*> path) {
        auto* found = find(path)->getComponent<Recorder>();
        REQUIRE(found);
        return *found;
    }
    std::vector<PrefabDifference> differences(const char* name = "First") {
        auto found = findDifferences(*find({name}));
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
    void replace(const std::string& name, const std::string& text) {
        write(name + ".prefab", text);
        REQUIRE(assets.reload("res://" + name + ".prefab").ok());
    }
    // As the editor does it.
    void apply(const std::vector<PrefabDifference>& chosen, std::size_t level, const std::string& name) {
        GameObject* instance = find({"First"});
        REQUIRE(level < prefabsOf(*instance, chosen.front()).size());
        CHECK(prefabsOf(*instance, chosen.front())[level].path() == "res://" + name + ".prefab");
        const auto applied = applyDifferences(*instance, chosen, level);
        INFO((applied.ok() ? "" : applied.error().text()));
        REQUIRE(applied.ok());
        CHECK(applied->refused.empty());
        replace(name, applied->prefab);
        change(changesToRevert(*instance, applied->applied));
        // What is in memory is what the files say.
        const std::string saved = save();
        load(saved);
        CHECK(save() == saved);
        for (const auto& message : log->messages()) {
            INFO(message.text);
            CHECK((message.severity < beagle::Severity::Warning ||
                   std::ranges::any_of(expected, [&](const std::string& text) {
                       return message.text.find(text) != std::string::npos;
                   })));
        }
    }
};

}  // namespace

TEST_CASE("a prefab can contain prefabs on several levels, and the outermost change counts") {
    for (const WorldMode mode : {WorldMode::Edit, WorldMode::Play}) {
        Nested f(mode);
        CHECK(f.recorder({"First", "Left"}).number == 10);
        CHECK(f.recorder({"First", "Left"}).text == "lamp");
        CHECK(f.recorder({"First", "Left", "Bulb"}).number == 200);
        CHECK(f.recorder({"First", "Right", "Bulb"}).number == 2000);
        CHECK(f.recorder({"Second", "Right", "Bulb"}).number == 2);
        CHECK(f.find({"Second", "Right"})->transform().position() == Vec2{7, 0});
        CHECK(f.find({"First", "Hall"})->parent() == f.find({"First"}));
        CHECK(f.find({"Second", "Left", "Bulb", "Moth"}));
        CHECK(f.scene().objectCount() == 14);
    }
}

TEST_CASE("references in nested prefabs lead to objects of the same instance") {
    Nested f;
    for (const char* name : {"First", "Second"}) {
        const Recorder& hall = f.recorder({name, "Hall"});
        CHECK(f.world->find(hall.target) == f.find({name, "Left", "Bulb"}));
        CHECK(f.world->find(hall.other) == &f.recorder({name, "Left", "Bulb"}));
        REQUIRE(hall.list.size() == 1);
        CHECK(f.world->find(hall.list.front()) == f.find({name, "Right"}));
        CHECK(f.world->find(f.recorder({name, "Right"}).target) == f.find({name, "Right", "Bulb"}));
        CHECK(f.world->find(f.recorder({name, "Moth"}).target) == f.find({name, "Hall"}));
    }
}

TEST_CASE("an instance of a nested prefab can be created during play") {
    Nested f(WorldMode::Play);
    const auto created = f.world->instantiate("res://house.prefab", {.name = "Third"});
    REQUIRE(created.ok());
    f.frame();
    CHECK(f.recorder({"Third", "Left", "Bulb"}).number == 200);
    CHECK(f.world->find(f.recorder({"Third", "Hall"}).target) == f.find({"Third", "Left", "Bulb"}));
}

TEST_CASE("saving names what is inside nested prefabs by a path with one ID for each level") {
    Nested f;
    f.recorder({"First", "Left"}).target = f.find({"Second", "Right", "Bulb"})->handle();
    f.recorder({"First", "Left"}).other = f.recorder({"Second", "Right", "Bulb"}).handle();
    f.recorder({"First", "Left", "Bulb"}).setEnabled(false);
    f.find({"First", "Right", "Bulb"})->destroy();
    f.find({"First", "Right"})->addComponent<EarlyRecorder>()->text = "extra";
    f.scene().createObject("Shade", f.find({"First", "Right"}))->transform().setPosition({1, 2});
    f.world->applyDestruction();

    const std::string saved = f.save();
    f.load(saved);

    CHECK(f.save() == saved);
    CHECK(saved.find(R"("$object": ["0000000000000012", "00000000000000f2", "00000000000000c3", "00000000000000a2"])") !=
          std::string::npos);
    CHECK(saved.find(R"("component": "00000000000000b2")") != std::string::npos);
    CHECK(f.world->find(f.recorder({"First", "Left"}).target) == f.find({"Second", "Right", "Bulb"}));
    CHECK(f.world->find(f.recorder({"First", "Left"}).other) == &f.recorder({"Second", "Right", "Bulb"}));
    CHECK_FALSE(f.recorder({"First", "Left", "Bulb"}).enabled());
    CHECK_FALSE(f.find({"First", "Right"})->findChild("Bulb"));
    CHECK(f.find({"First", "Right"})->getComponent<EarlyRecorder>()->text == "extra");
    CHECK(f.find({"First", "Right", "Shade"})->transform().position() == Vec2{1, 2});
    CHECK(f.log->count(beagle::Severity::Warning) == 0);
}

TEST_CASE("an instance can be placed inside something that came from a nested prefab") {
    Nested f;
    const auto extra = f.world->instantiate("res://lamp.prefab", {.parent = f.find({"First", "Left", "Bulb"}), .name = "Extra"});
    REQUIRE(extra.ok());
    const std::string saved = f.save();
    f.load(saved);
    CHECK(f.save() == saved);
    CHECK(f.find({"First", "Left", "Extra"})->parent() == f.find({"First", "Left", "Bulb"}));
}

TEST_CASE("a changed prefab updates instances on every level, except for what they override") {
    Nested f;
    CHECK_FALSE(hasOutdatedInstances(f.scene()));
    std::string changed = lamp;
    changed.replace(changed.find("\"lamp\""), 6, "\"new\"");
    changed.replace(changed.find("\"number\": 2"), 11, "\"number\": 5");
    f.replace("lamp", changed);
    CHECK(hasOutdatedInstances(f.scene()));

    f.change(changesToUpdate(f.scene()));

    CHECK_FALSE(hasOutdatedInstances(f.scene()));
    CHECK(f.recorder({"First", "Left"}).text == "new");
    CHECK(f.recorder({"Second", "Right", "Bulb"}).number == 5);
    CHECK(f.recorder({"Second", "Left", "Bulb"}).number == 200);
    CHECK(f.recorder({"First", "Right", "Bulb"}).number == 2000);
}

TEST_CASE("the differences of an instance do not include those of the prefabs inside") {
    Nested f;
    CHECK(f.differences("Second").empty());
    const auto found = f.differences();
    REQUIRE(found.size() == 1);
    CHECK(found.front().object == f.find({"First", "Right", "Bulb"})->fileId());
    CHECK(found.front().component == f.recorder({"First", "Right", "Bulb"}).fileId());
    f.change(changesToRevert(*f.find({"First"}), found));
    CHECK(f.recorder({"First", "Right", "Bulb"}).number == 2);
}

TEST_CASE("the changes that prefabs make inside each other name the prefab that decides") {
    Nested f;
    const auto found = findChangesInside(*f.find({"First"}));
    REQUIRE(found.ok());
    const auto prefabOf = [&](const Recorder& recorder) {
        for (const InsideChange& change : *found) {
            if (change.component == recorder.fileId() && change.property == "number") {
                return change.prefab;
            }
        }
        return std::string();
    };
    CHECK(found->size() == 3);
    CHECK(prefabOf(f.recorder({"First", "Left"})) == "res://room.prefab");
    CHECK(prefabOf(f.recorder({"First", "Left", "Bulb"})) == "res://house.prefab");
    CHECK(prefabOf(f.recorder({"First", "Right"})).empty());
}

TEST_CASE("a change can be applied to the prefab of each level") {
    const std::pair<const char*, std::pair<int, int>> expected[] = {{"house", {2000, 2}}, {"room", {2000, 2}}, {"lamp", {2000, 2000}}};
    for (std::size_t level = 0; level < 3; ++level) {
        Nested f;
        const auto found = f.differences();
        CHECK(prefabsOf(*f.find({"First"}), found.front()).size() == 3);
        f.apply(found, level, expected[level].first);
        CHECK(f.differences().empty());
        CHECK(f.recorder({"First", "Right", "Bulb"}).number == 2000);
        CHECK(f.recorder({"Second", "Right", "Bulb"}).number == 2000);
        // A lamp of its own only changes with the lamp.
        const auto single = f.world->instantiate("res://lamp.prefab", {.name = "Single"});
        REQUIRE(single.ok());
        CHECK(f.recorder({"Single", "Bulb"}).number == expected[level].second.second);
    }
}

TEST_CASE("the place and name of a nested instance belong to the prefab that contains it") {
    Nested f;
    f.find({"First", "Right"})->transform().setPosition({9, 9});
    f.find({"First", "Right"})->setName("Corner");
    std::vector<PrefabDifference> own;
    for (const PrefabDifference& difference : f.differences()) {
        if (difference.property != "number") {
            CHECK(prefabsOf(*f.find({"First"}), difference).size() == 2);
            own.push_back(difference);
        }
    }
    REQUIRE(own.size() == 2);
    f.apply(own, 1, "room");
    CHECK(f.find({"Second", "Corner"}));
    // The house says where this lamp is, and it is outside of the room.
    CHECK(f.find({"Second", "Corner"})->transform().position() == Vec2{7, 0});
}

TEST_CASE("what an instance adds and removes inside a nested prefab can be applied on every level") {
    for (std::size_t level = 0; level < 3; ++level) {
        INFO(level);
        Nested f;
        // The prefabs refer to the bulb that is removed, and the house changes it.
        f.expected = {"a reference is left empty", "refers to something that the prefab no longer has"};
        f.change(changesToRevert(*f.find({"First"}), f.differences()));
        GameObject* right = f.find({"First", "Right"});
        GameObject* shade = f.scene().createObject("Shade", right);
        auto* added = right->addComponent<EarlyRecorder>();
        added->target = shade->handle();
        added->list = {right->handle()};
        shade->addComponent<Recorder>()->other = f.recorder({"First", "Right"}).handle();
        f.find({"First", "Right", "Bulb"})->destroy();
        f.world->applyDestruction();
        clearDeadReferences(f.scene());

        f.apply(f.differences(), level, level == 0 ? "house" : level == 1 ? "room" : "lamp");

        CHECK(f.differences().empty());
        for (const char* name : {"First", "Second"}) {
            CHECK_FALSE(f.find({name, "Right"})->findChild("Bulb"));
            const auto* extra = f.find({name, "Right"})->getComponent<EarlyRecorder>();
            REQUIRE(extra);
            CHECK(f.world->find(extra->target) == f.find({name, "Right", "Shade"}));
            REQUIRE(extra->list.size() == 1);
            CHECK(f.world->find(extra->list.front()) == f.find({name, "Right"}));
            CHECK(f.world->find(f.recorder({name, "Right", "Shade"}).other) == &f.recorder({name, "Right"}));
        }
    }
}

TEST_CASE("changes to what a prefab adds to a nested instance are applied to that addition") {
    Nested f;
    f.change(changesToRevert(*f.find({"First"}), f.differences()));
    f.recorder({"First", "Moth"}).number = 77;
    f.apply(f.differences(), 0, "house");
    CHECK(f.recorder({"Second", "Moth"}).number == 77);
    f.recorder({"First", "Moth"}).number = 78;
    f.apply(f.differences(), 1, "room");
    // The house still has its own number.
    CHECK(f.recorder({"Second", "Moth"}).number == 77);
}

TEST_CASE("an object that a prefab adds to a nested instance can be removed from it") {
    Nested f;
    f.change(changesToRevert(*f.find({"First"}), f.differences()));
    f.find({"First", "Moth"})->destroy();
    f.world->applyDestruction();
    f.apply(f.differences(), 1, "room");
    CHECK_FALSE(f.find({"Second", "Left", "Bulb"})->findChild("Moth"));
}

TEST_CASE("a nested instance can be removed from the prefab that contains it") {
    Nested f;
    f.find({"First", "Left"})->destroy();
    f.world->applyDestruction();
    clearDeadReferences(f.scene());
    std::vector<PrefabDifference> removal;
    for (const PrefabDifference& difference : f.differences()) {
        if (difference.kind == Kind::RemovedObject) {
            CHECK(prefabsOf(*f.find({"First"}), difference).size() == 2);
            removal.push_back(difference);
        }
    }
    REQUIRE(removal.size() == 1);
    const auto applied = applyDifferences(*f.find({"First"}), removal, 1);
    REQUIRE(applied.ok());
    CHECK(applied->prefab.find("Left") == std::string::npos);
    CHECK(applied->prefab.find("Moth") == std::string::npos);
    CHECK(applied->prefab.find("Right") != std::string::npos);
}

TEST_CASE("a prefab that contains itself is an error that names the circle") {
    Nested f;
    f.replace("lamp", prefab(R"({"id": "00000000000000a1", "name": "Lamp", "components": []},)" +
                             instance("a3", "Tiny", "house", "", "a1")));
    CHECK_FALSE(f.world->instantiate("res://house.prefab").ok());
    f.load(street);
    CHECK(f.log->contains("a prefab contains itself: res://house.prefab > res://room.prefab > res://lamp.prefab > "
                          "res://house.prefab"));
    // Nothing is lost.
    CHECK(f.scene().objectCount() == 2);
    const std::string saved = f.save();
    f.replace("lamp", lamp);
    f.load(saved);
    CHECK(f.recorder({"First", "Right", "Bulb"}).number == 2000);
}

TEST_CASE("placing a prefab in one that it contains is refused") {
    Nested f;
    const auto load = [&](const char* name) { return f.assets.load<PrefabAsset>(name); };
    CHECK(checkNesting(f.assets, "res://house.prefab", load("res://lamp.prefab")).ok());
    CHECK_FALSE(checkNesting(f.assets, "res://lamp.prefab", load("res://lamp.prefab")).ok());
    CHECK_FALSE(checkNesting(f.assets, "res://lamp.prefab", load("res://house.prefab")).ok());
    CHECK_FALSE(checkNesting(f.assets, "res://room.prefab", load("res://house.prefab")).ok());
}

TEST_CASE("more than 16 levels of prefabs are refused") {
    Nested f;
    f.write("p1.prefab", lamp);
    for (int i = 2; i <= 17; ++i) {
        f.write(std::format("p{}.prefab", i), prefab(R"({"id": "00000000000000a1", "components": []},)" +
                                                     instance("a2", "Inner", std::format("p{}", i - 1), "", "a1")));
    }
    f.assets.refresh();
    CHECK_FALSE(f.world->instantiate("res://p17.prefab").ok());
    CHECK(f.world->instantiate("res://p16.prefab").ok());
    CHECK_FALSE(f.world->instantiate("res://p17.prefab").ok());
}

TEST_CASE("a missing prefab inside another leaves the rest as it is, and comes back later") {
    Nested f;
    f.replace("room", prefab(R"({"id": "00000000000000c1", "name": "Room", "components": []},)" +
                             instance("c2", "Left", "gone", "", "c1") + "," + instance("c3", "Right", "lamp", "", "c1")));
    f.load(street);
    CHECK(f.find({"First", "Left"})->children().empty());
    CHECK(f.recorder({"First", "Right", "Bulb"}).number == 2000);
    const std::string saved = f.save();
    f.write("gone.prefab", lamp);
    f.assets.refresh();
    f.load(saved);
    CHECK(f.find({"First", "Left", "Bulb"}));
}

TEST_CASE("a nested prefab can be opened like a scene, and has the same content after saving") {
    Nested f;
    REQUIRE(f.world->loadPrefabText(room, "res://room.prefab").ok());
    CHECK(f.find({"Room", "Left"})->prefab());
    f.recorder({"Room", "Right", "Bulb"}).number = 50;
    const auto text = writePrefab(f.scene());
    REQUIRE(text.ok());
    REQUIRE(f.world->loadPrefabText(*text, "res://room.prefab").ok());
    CHECK(*writePrefab(f.scene()) == *text);
    f.replace("room", *text);
    f.load(street);
    CHECK(f.recorder({"Second", "Right", "Bulb"}).number == 50);
    CHECK(f.recorder({"Second", "Left", "Bulb"}).number == 200);
    CHECK(f.world->find(f.recorder({"Second", "Moth"}).target) == f.find({"Second", "Hall"}));
}

TEST_CASE("a prefab made from an object with instances keeps them as instances") {
    Nested f;
    GameObject* town = f.scene().createObject("Town");
    REQUIRE(f.find({"First"})->setParent(town).ok());
    REQUIRE(f.find({"Second"})->setParent(f.find({"First", "Right", "Bulb"})).ok());
    auto* recorder = town->addComponent<Recorder>();
    recorder->target = f.find({"First", "Right", "Bulb"})->handle();
    recorder->other = f.recorder({"First", "Right", "Bulb"}).handle();
    f.scene().createObject("Sign", f.find({"First", "Right"}))->addComponent<Recorder>()->target = town->handle();
    f.recorder({"First", "Right"}).target = f.find({"Second", "Moth"})->handle();

    const auto made = makePrefab(*town);
    REQUIRE(made.ok());
    CHECK(made->cleared.empty());
    f.write("town.prefab", made->text);
    f.assets.refresh();
    const auto asset = f.assets.load<PrefabAsset>("res://town.prefab");
    REQUIRE(asset);
    REQUIRE(linkToPrefab(*town, asset).ok());

    CHECK(f.differences("Town").empty());
    CHECK_FALSE(f.find({"First"})->prefab());
    const std::string saved = f.save();
    f.load(saved);
    CHECK(f.save() == saved);
    const auto copy = f.world->instantiate("res://town.prefab", {.name = "Copy"});
    REQUIRE(copy.ok());
    CHECK(f.world->find(f.recorder({"Copy"}).target) == f.find({"Copy", "First", "Right", "Bulb"}));
    CHECK(f.world->find(f.recorder({"Copy"}).other) == &f.recorder({"Copy", "First", "Right", "Bulb"}));
    CHECK(f.world->find(f.recorder({"Copy", "Sign"}).target) == f.find({"Copy"}));
    CHECK(f.world->find(f.recorder({"Copy", "First", "Right"}).target) == f.find({"Copy", "Second", "Moth"}));
    CHECK(f.recorder({"Copy", "First", "Right", "Bulb"}).number == 2000);
    CHECK(f.log->count(beagle::Severity::Warning) == 0);
}

TEST_CASE("unlinking an instance makes ordinary objects on every level") {
    Nested f;
    unlinkFromPrefab(*f.find({"First"}));
    const std::string saved = f.save();
    f.load(saved);
    CHECK(f.save() == saved);
    f.replace("lamp", prefab(R"({"id": "00000000000000a1", "components": []})"));
    f.load(saved);
    CHECK(f.recorder({"First", "Right", "Bulb"}).number == 2000);
    CHECK_FALSE(f.find({"Second", "Right"})->findChild("Bulb"));
}
