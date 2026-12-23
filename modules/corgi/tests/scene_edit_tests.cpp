#include "mutt/corgi/scene_edit.h"
#include "world_fixture.h"

using namespace mutt;
using namespace mutt::corgi;
using namespace mutt::corgi::test;

namespace {

struct EditFixture : Fixture {
    EditFixture() : Fixture(WorldMode::Edit) {}

    std::string text() { return writeScene(scene()).value(); }
    ObjectChange stateOf(GameObject& object) {
        const auto siblings = object.parent() ? object.parent()->children() : scene().roots();
        std::size_t index = 0;
        while (siblings[index].get() != &object) {
            ++index;
        }
        return {object.fileId(),
                ObjectState{object.parent() ? object.parent()->fileId() : Id64{}, index, writeObject(object).value()}};
    }
};

}  // namespace

TEST_CASE("a deleted tree is restored with its references") {
    EditFixture f;
    f.scene().createObject("first");
    Recorder* parent = f.add("parent");
    Recorder* child = f.add("child", &parent->gameObject());
    Recorder* last = f.add("last");
    parent->target = child->gameObject().handle();
    child->other = parent->handle();
    last->target = child->gameObject().handle();
    last->list = {parent->gameObject().handle(), last->gameObject().handle()};
    const std::string before = f.text();
    const std::vector<ObjectChange> states{f.stateOf(child->gameObject()), f.stateOf(parent->gameObject()),
                                           f.stateOf(last->gameObject())};

    parent->gameObject().destroy();
    f.world->applyDestruction();
    clearDeadReferences(f.scene());
    CHECK_FALSE(last->target);
    CHECK(last->list.size() == 2);
    CHECK_FALSE(last->list[0]);
    CHECK(f.world->objectCount() == 2);

    REQUIRE(applyChanges(f.scene(), states).ok());
    CHECK(f.text() == before);
    CHECK(f.world->find(last->target)->name() == "child");
}

TEST_CASE("applying a state keeps the objects and components that exist") {
    EditFixture f;
    Recorder* recorder = f.add("a");
    recorder->number = 1;
    const ObjectChange before = f.stateOf(recorder->gameObject());
    recorder->number = 2;
    recorder->text = "changed";
    recorder->setEnabled(false);
    recorder->gameObject().setName("b");
    recorder->gameObject().transform().setPosition({1, 2});
    recorder->gameObject().addComponent<EarlyRecorder>();

    REQUIRE(applyChanges(f.scene(), {&before, 1}).ok());
    CHECK(f.scene().find("a")->getComponents<Recorder>() == std::vector<Recorder*>{recorder});
    CHECK(recorder->number == 1);
    CHECK(recorder->text.empty());
    CHECK(recorder->enabled());
    CHECK(recorder->transform().position() == Vec2{});
}

TEST_CASE("objects can swap places between parent and child") {
    EditFixture f;
    GameObject* a = f.scene().createObject("a");
    GameObject* b = f.scene().createObject("b", a);
    f.scene().createObject("c");
    const std::string before = f.text();
    const std::vector<ObjectChange> old{f.stateOf(*a), f.stateOf(*b)};
    REQUIRE(b->setParent(nullptr, Keep::Local, 0).ok());
    REQUIRE(a->setParent(b, Keep::Local).ok());
    const std::string after = f.text();
    const std::vector<ObjectChange> now{f.stateOf(*a), f.stateOf(*b)};

    REQUIRE(applyChanges(f.scene(), old).ok());
    CHECK(f.text() == before);
    CHECK(b->parent() == a);
    REQUIRE(applyChanges(f.scene(), now).ok());
    CHECK(f.text() == after);
    CHECK(a->parent() == b);
}

TEST_CASE("components of unknown types are restored unchanged") {
    EditFixture f;
    REQUIRE(f.world
                ->loadSceneText(R"({"format": "mutt.scene", "version": 1, "objects": [
                    {"id": "0000000000000001", "name": "a", "components": [
                      {"id": "00000000000000a1", "type": "Alien", "properties": {"legs": [1, {"x": null}]}},
                      {"id": "00000000000000a2", "type": "Recorder", "properties": {"nope": 5}}]}]})",
                                "res://a.scene")
                .ok());
    const std::string before = f.text();
    const std::vector<ObjectChange> state{f.stateOf(*f.scene().find("a"))};
    f.scene().find("a")->destroy();
    f.world->applyDestruction();
    REQUIRE(applyChanges(f.scene(), state).ok());
    CHECK(f.text() == before);
}

TEST_CASE("an edited world visits components in tree order") {
    EditFixture f;
    f.add("a");
    GameObject& b = f.add("b")->gameObject();
    REQUIRE(b.setParent(nullptr, Keep::Local, 0).ok());
    f.world->orderByTree();
    Lines names;
    f.world->each<Recorder>([&](const Recorder& recorder) { names.push_back(recorder.gameObject().name()); });
    CHECK(names == Lines{"b", "a"});
}
