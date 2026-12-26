#include "mutt/corgi/scene_service.h"
#include "world_fixture.h"

using namespace mutt;
using namespace mutt::corgi;
using namespace mutt::corgi::test;

namespace {

std::string sceneWith(const std::string& name, bool persistent = false) {
    return R"({"format": "mutt.scene", "version": 1, "objects": [{"id": "0000000000000001", "name": ")" + name +
           R"(", "persistent": )" + (persistent ? "true" : "false") +
           R"(, "components": [{"id": "0000000000000002", "type": "Recorder"}]}]})";
}

struct Scenes : Fixture {
    Scenes() {
        write("farm.scene", sceneWith("Farm"));
        write("house.scene", sceneWith("House"));
        write("forest.scene", sceneWith("Forest"));
        write("music.scene", sceneWith("Music", true));
        write("broken.scene", "{");
        REQUIRE(assets.openIndex(labrador::IndexSource::Scan).ok());
        REQUIRE(world->loadScene("res://farm.scene").ok());
        frame();
        take();
    }
    std::shared_ptr<LoadedScene> add(const std::string& name) {
        auto loaded = world->requestAddedScene("res://" + name + ".scene");
        frame();
        return loaded;
    }
    void next(int frames = 10) {
        for (int i = 0; i < frames; ++i) {
            world->updateLoading();
            frame();
        }
    }
    Lines paths() const {
        Lines paths;
        for (const auto& loaded : world->service<SceneService>()->loaded()) {
            paths.push_back(loaded->path());
        }
        return paths;
    }
};

}  // namespace

TEST_CASE("an added scene appears in step 6 and leaves the others alone") {
    Scenes f;
    const auto house = f.world->requestAddedScene("res://house.scene");
    CHECK_FALSE(house->isLoaded());
    CHECK(house->path() == "res://house.scene");
    CHECK(house->roots().empty());

    f.frame();

    CHECK(house->isLoaded());
    REQUIRE(house->roots().size() == 1);
    CHECK(f.world->find(house->roots().front())->name() == "House");
    CHECK(f.paths() == Lines{"res://farm.scene", "res://house.scene"});
    CHECK(f.scene().path() == "res://farm.scene");
    CHECK(f.world->findByName("House"));
    CHECK(f.take() == Lines{"Farm OnFixedUpdate", "Farm OnUpdate", "House OnCreate", "House OnEnable"});
    f.frame();
    CHECK(f.take() == Lines{"House OnStart", "Farm OnFixedUpdate", "House OnFixedUpdate", "Farm OnUpdate",
                            "House OnUpdate"});
}

TEST_CASE("unloading a scene destroys only its own objects") {
    Scenes f;
    const auto house = f.add("house");
    f.frame();
    f.take();
    REQUIRE(house->unload().ok());
    REQUIRE(house->unload().ok());
    CHECK(house->isLoaded());

    f.world->runPhase(Phase::Structure, {});

    CHECK(f.take() == Lines{"House OnDisable", "House OnDestroy"});
    CHECK_FALSE(house->isLoaded());
    CHECK(house->roots().empty());
    CHECK(house->unload().ok());
    CHECK(f.world->findByName("Farm"));
}

TEST_CASE("the last scene cannot be unloaded, and the next one takes the place of the main scene") {
    Scenes f;
    const auto farm = f.scene().loaded();
    CHECK_FALSE(farm->unload().ok());
    const auto house = f.add("house");

    REQUIRE(farm->unload().ok());
    CHECK_FALSE(house->unload().ok());
    f.frame();

    CHECK(f.scene().path() == "res://house.scene");
    CHECK_FALSE(house->unload().ok());
}

TEST_CASE("scenes that unload each other while they are destroyed leave one") {
    Scenes f;
    const auto house = f.add("house");
    const auto forest = f.add("forest");
    f.world->findByName("Farm")->getComponent<Recorder>()->hook = [&](const std::string& callback) {
        if (callback == "OnDestroy") {
            CHECK_FALSE(forest->unload().ok());
        }
    };
    REQUIRE(f.scene().loaded()->unload().ok());
    REQUIRE(house->unload().ok());
    f.frame();
    CHECK(f.paths() == Lines{"res://forest.scene"});
}

TEST_CASE("a scene that was unloaded before it appeared never does") {
    Scenes f;
    const auto house = f.world->requestAddedScene("res://house.scene");
    const auto load = f.world->addSceneAsync("res://forest.scene");
    REQUIRE(house->unload().ok());
    REQUIRE(load->added()->unload().ok());
    f.next();
    CHECK(f.paths() == Lines{"res://farm.scene"});
    CHECK(load->error());
}

TEST_CASE("the same scene can be loaded twice, with its own objects each time") {
    Scenes f;
    const auto one = f.add("house");
    const auto two = f.add("house");
    REQUIRE(one->roots().size() == 1);
    REQUIRE(two->roots().size() == 1);
    CHECK(one->roots() != two->roots());
    REQUIRE(one->unload().ok());
    f.frame();
    CHECK(f.world->find(two->roots().front()));
}

TEST_CASE("a persistent object outlives its scene and is not created twice") {
    Scenes f;
    const auto music = f.add("music");
    GameObject* object = f.world->findByName("Music");
    REQUIRE(object);
    CHECK(music->roots().empty());
    const auto handle = object->handle();
    CHECK(f.add("music")->isLoaded());
    CHECK(f.world->service<SceneService>()->findAll("Music").size() == 1);

    REQUIRE(music->unload().ok());
    f.frame();
    REQUIRE(f.world->find(handle));
    CHECK(&f.world->find(handle)->scene() == &f.scene());

    f.world->requestScene("res://house.scene");
    f.frame();
    CHECK(f.world->find(handle));
    CHECK(f.paths() == Lines{"res://house.scene"});
}

TEST_CASE("changing scene replaces every scene and cancels what was requested before") {
    Scenes f;
    const auto house = f.add("house");
    const auto before = f.world->requestAddedScene("res://house.scene");
    const auto loading = f.world->addSceneAsync("res://house.scene");
    f.world->requestScene("res://forest.scene");
    const auto after = f.world->requestAddedScene("res://farm.scene");
    f.next();
    CHECK(f.paths() == Lines{"res://forest.scene", "res://farm.scene"});
    CHECK_FALSE(house->isLoaded());
    CHECK(before->error());
    CHECK(loading->error());
    CHECK(loading->added()->error());
    CHECK(after->isLoaded());
}

TEST_CASE("a scene is added in the background, once it is ready and activated") {
    Scenes f;
    const auto load = f.world->addSceneAsync("res://house.scene", false);
    REQUIRE(load->added());
    f.next();
    CHECK(load->isReady());
    CHECK_FALSE(load->added()->isLoaded());
    load->activate();
    f.next(1);
    CHECK(load->added()->isLoaded());
    CHECK(f.paths() == Lines{"res://farm.scene", "res://house.scene"});
}

TEST_CASE("a scene that is added after a change in the background joins the new scene") {
    Scenes f;
    // The asset of the added scene is ready first.
    REQUIRE(f.assets.load<SceneAsset>("res://house.scene"));
    const auto change = f.world->loadSceneAsync("res://forest.scene");
    const auto house = f.world->addSceneAsync("res://house.scene");
    f.next();
    CHECK(f.paths() == Lines{"res://forest.scene", "res://house.scene"});
    CHECK_FALSE(change->error());
    CHECK(house->added()->isLoaded());
}

TEST_CASE("a scene that cannot be added gives a reason and leaves the others alone") {
    Scenes f;
    const auto broken = f.add("broken");
    const auto missing = f.world->addSceneAsync("res://missing.scene");
    f.next();
    CHECK_FALSE(broken->isLoaded());
    CHECK(broken->error());
    CHECK(missing->error());
    CHECK(missing->added()->error());
    CHECK(f.paths() == Lines{"res://farm.scene"});
}

TEST_CASE("objects move between scenes with their descendants") {
    Scenes f;
    const auto house = f.add("house");
    GameObject* farm = f.world->findByName("Farm");
    GameObject* child = f.scene().createObject("Child", farm);
    CHECK_FALSE(child->moveToScene(*house->scene()).ok());
    REQUIRE(farm->setPersistent(true).ok());

    REQUIRE(farm->moveToScene(*house->scene()).ok());

    CHECK(&child->scene() == house->scene());
    CHECK_FALSE(farm->persistent());
    CHECK(house->roots().size() == 2);
    CHECK(f.scene().roots().empty());

    GameObject* parent = f.scene().createObject("Parent");
    REQUIRE(farm->setParent(parent).ok());
    CHECK(&child->scene() == &f.scene());
    REQUIRE(house->unload().ok());
    f.frame();
    CHECK(f.world->findByName("Child"));
}

TEST_CASE("objects are created in the scene that was asked for") {
    Scenes f;
    const auto house = f.add("house");
    const SceneService& scenes = *f.world->service<SceneService>();
    REQUIRE(scenes.createObject("Lamp", {}, house).ok());
    REQUIRE(scenes.createObject("Fence", {}).ok());
    CHECK(house->scene()->find("Lamp"));
    CHECK(f.scene().find("Fence"));
    REQUIRE(house->unload().ok());
    f.frame();
    CHECK_FALSE(scenes.createObject("Lamp", {}, house).ok());
}

TEST_CASE("an object that is created while scenes end does not outlive them") {
    Scenes f;
    f.add("house");
    Handle<GameObject> coin;
    Handle<Component> recorder;
    f.world->findByName("House")->getComponent<Recorder>()->hook = [&](const std::string& callback) {
        if (callback == "OnDestroy") {
            // It goes into the first scene, which has ended already.
            Recorder* created = f.Fixture::add("Coin");
            coin = created->gameObject().handle();
            recorder = created->handle();
        }
    };

    REQUIRE(f.world->loadScene("res://forest.scene").ok());

    REQUIRE(coin);
    CHECK_FALSE(f.world->find(coin));
    CHECK_FALSE(f.world->find(recorder));
    f.frame();
    CHECK(f.world->objectCount() == 1);
}
