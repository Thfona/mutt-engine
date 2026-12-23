#include "world_fixture.h"

using namespace mutt;
using namespace mutt::corgi;
using namespace mutt::corgi::test;

TEST_CASE("an object created during play runs its callbacks in the documented order") {
    Fixture f;
    Recorder* a = f.add("a");
    CHECK(f.world->find(a->gameObject().handle()) == &a->gameObject());
    CHECK(f.take().empty());

    f.frame();
    CHECK(f.take() == Lines{"a OnCreate", "a OnEnable"});
    f.frame(2);
    CHECK(f.take() == Lines{"a OnStart", "a OnFixedUpdate", "a OnFixedUpdate", "a OnUpdate"});

    a->gameObject().destroy();
    CHECK(f.world->find(a->handle()) == a);
    f.frame();
    CHECK(f.take() == Lines{"a OnDisable", "a OnDestroy"});
    CHECK(f.world->objectCount() == 0);
    CHECK(f.world->componentCount() == 0);
}

TEST_CASE("OnCreate runs for all objects before OnEnable runs for any") {
    Fixture f;
    f.add("a");
    f.add("b");
    f.frame();
    CHECK(f.take() == Lines{"a OnCreate", "b OnCreate", "a OnEnable", "b OnEnable"});
}

TEST_CASE("components run by execution order, then by creation order") {
    Fixture f;
    f.add("a");
    f.add("b");
    f.scene().createObject("early")->addComponent<EarlyRecorder>();
    f.frame();
    f.take();
    f.frame(0);
    CHECK(f.take() == Lines{"early OnStart", "a OnStart", "b OnStart", "early OnUpdate", "a OnUpdate", "b OnUpdate"});
}

TEST_CASE("an inactive object is created but does not run until it is activated") {
    Fixture f;
    Recorder* a = f.add("a");
    a->gameObject().setActive(false);
    f.frame();
    f.frame();
    CHECK(f.take() == Lines{"a OnCreate"});

    a->gameObject().setActive(true);
    CHECK(f.take() == Lines{"a OnEnable"});
    f.frame(0);
    CHECK(f.take() == Lines{"a OnStart", "a OnUpdate"});

    a->gameObject().setActive(false);
    a->gameObject().setActive(true);
    f.frame(0);
    CHECK(f.take() == Lines{"a OnDisable", "a OnEnable", "a OnUpdate"});
}

TEST_CASE("deactivating a parent disables its descendants") {
    Fixture f;
    Recorder* parent = f.add("parent");
    Recorder* child = f.add("child", &parent->gameObject());
    f.frame();
    f.take();
    parent->gameObject().setActive(false);
    CHECK_FALSE(child->isActive());
    CHECK(child->gameObject().active());
    CHECK(f.take() == Lines{"parent OnDisable", "child OnDisable"});
}

TEST_CASE("a disabled component does not run") {
    Fixture f;
    Recorder* a = f.add("a");
    f.frame();
    f.frame();
    f.take();
    a->setEnabled(false);
    f.frame();
    CHECK(f.take() == Lines{"a OnDisable"});
    a->setEnabled(true);
    f.frame(0);
    CHECK(f.take() == Lines{"a OnEnable", "a OnUpdate"});
}

TEST_CASE("an object created and destroyed in the same frame gets no callbacks") {
    Fixture f;
    f.add("a")->gameObject().destroy();
    f.frame();
    CHECK(f.take().empty());
    CHECK(f.world->objectCount() == 0);
}

TEST_CASE("an object that destroys itself during its update stays valid until step 6") {
    Fixture f;
    Recorder* a = f.add("a");
    const auto handle = a->gameObject().handle();
    bool validAfterDestroy = false;
    a->hook = [&](const std::string& callback) {
        if (callback == "OnUpdate") {
            a->gameObject().destroy();
            validAfterDestroy = f.world->find(handle) != nullptr && !a->isActive();
        }
    };
    f.frame();
    f.frame(0);
    CHECK(validAfterDestroy);
    CHECK(f.world->find(handle) == nullptr);
    CHECK(f.take().back() == "a OnDestroy");
}

TEST_CASE("children are destroyed before their parent") {
    Fixture f;
    Recorder* parent = f.add("parent");
    Recorder* child = f.add("child", &parent->gameObject());
    f.frame();
    f.take();
    child->gameObject().destroy();
    parent->gameObject().destroy();
    f.frame();
    CHECK(f.take() == Lines{"child OnDisable", "child OnDestroy", "parent OnDisable", "parent OnDestroy"});
}

TEST_CASE("a component can be destroyed without its object, but a Transform cannot") {
    Fixture f;
    Recorder* a = f.add("a");
    GameObject& object = a->gameObject();
    f.frame();
    f.take();
    a->destroy();
    object.transform().destroy();
    CHECK(object.getComponent<Recorder>() == nullptr);
    f.frame();
    CHECK(f.take() == Lines{"a OnDisable", "a OnDestroy"});
    CHECK(f.world->objectCount() == 1);
    CHECK(object.getComponent<Transform>() == &object.transform());
    CHECK(f.log->contains("cannot be removed"));
}

TEST_CASE("objects created while step 6 runs are created in the same step") {
    Fixture f;
    f.add("a")->hook = [&](const std::string& callback) {
        if (callback == "OnCreate") {
            f.add("b");
        }
    };
    f.frame();
    CHECK(f.take() == Lines{"a OnCreate", "a OnEnable", "b OnCreate", "b OnEnable"});
}

TEST_CASE("endless spawning is stopped and reported") {
    Fixture f;
    int created = 0;
    std::function<void(const std::string&)> spawn = [&](const std::string& callback) {
        if (callback == "OnCreate") {
            ++created;
            f.add("copy")->hook = spawn;
        }
    };
    f.add("first")->hook = spawn;
    f.frame();
    CHECK(created == 32);
    CHECK(f.log->errorCount() == 1);
    CHECK(f.log->contains("objects keep creating or destroying others"));
}

TEST_CASE("during a pause only marked objects and their descendants update") {
    Fixture f;
    f.add("game");
    Recorder* menu = f.add("menu");
    menu->gameObject().setRunWhilePaused(true);
    f.add("button", &menu->gameObject());
    f.frame();
    f.frame();
    f.take();
    f.frame(0, true);
    CHECK(f.take() == Lines{"menu OnUpdate", "button OnUpdate"});
}

TEST_CASE("destroying a world ends every component") {
    Fixture f;
    f.add("a");
    f.frame();
    f.take();
    f.world.reset();
    CHECK(f.take() == Lines{"a OnDisable", "a OnDestroy"});
}

TEST_CASE("a world in edit mode calls no lifecycle callbacks and still finds its components") {
    Fixture f(WorldMode::Edit);
    Recorder* a = f.add("a");
    f.frame();
    f.frame();
    a->gameObject().setActive(false);
    a->gameObject().setActive(true);
    int found = 0;
    f.world->each<Recorder>([&](Recorder&) { ++found; });
    CHECK(found == 1);
    a->gameObject().destroy();
    f.frame();
    CHECK(f.world->objectCount() == 0);
    CHECK(f.take().empty());
}

TEST_CASE("each finds derived types and skips inactive components") {
    Fixture f;
    f.add("a");
    f.add("hidden")->gameObject().setActive(false);
    f.scene().createObject("early")->addComponent<EarlyRecorder>();
    f.frame();
    Lines names;
    f.world->each<Recorder>([&](Recorder& r) { names.push_back(r.gameObject().name()); });
    CHECK(names == Lines{"a", "early"});
}

namespace {
class Named final : public System {
public:
    Named(Lines& lines, std::string name, int order, bool edit)
        : lines_(lines), name_(std::move(name)), order_(order), edit_(edit) {}
    Phase phase() const override { return Phase::Update; }
    int order() const override { return order_; }
    bool runsInEditMode() const override { return edit_; }
    void run(World&, const FrameTime&) override { lines_.push_back(name_); }

private:
    Lines& lines_;
    std::string name_;
    int order_;
    bool edit_;
};
}  // namespace

TEST_CASE("systems run by order, then in the order they were added, and only marked ones run in edit mode") {
    Lines lines;
    const auto run = [&](WorldMode mode) {
        Fixture f(mode);
        f.world->addSystem<Named>(lines, "b", 0, true);
        f.world->addSystem<Named>(lines, "c", 0, false);
        f.world->addSystem<Named>(lines, "a", -1, false);
        f.frame();
        return std::exchange(lines, {});
    };
    CHECK(run(WorldMode::Play) == Lines{"a", "b", "c"});
    CHECK(run(WorldMode::Edit) == Lines{"b"});
}
