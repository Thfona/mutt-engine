#include "world_fixture.h"

using namespace mutt;
using namespace mutt::corgi;
using namespace mutt::corgi::test;

namespace {
std::string sceneWith(const std::string& name) {
    return R"({"format": "mutt.scene", "version": 1, "objects": [{"id": "0000000000000001", "name": ")" + name +
           R"(", "components": [{"id": "0000000000000002", "type": "Recorder"}]}]})";
}
struct SceneFixture : Fixture {
    SceneFixture() {
        write("one.scene", sceneWith("one"));
        write("two.scene", sceneWith("two"));
        write("broken.scene", "{ nonsense");
        REQUIRE(assets.openIndex(labrador::IndexSource::Scan).ok());
        REQUIRE(world->loadScene("res://one.scene").ok());
    }
};
}  // namespace

TEST_CASE("loading a scene runs OnCreate and OnEnable, and OnStart in the next frame") {
    SceneFixture f;
    CHECK(f.take() == Lines{"one OnCreate", "one OnEnable"});
    f.frame(0);
    CHECK(f.take() == Lines{"one OnStart", "one OnUpdate"});
}

TEST_CASE("a scene change happens in step 6 and ends the old scene first") {
    SceneFixture f;
    f.frame();
    f.take();
    f.world->requestScene("res://two.scene");
    CHECK(f.scene().path() == "res://one.scene");
    f.frame(0);
    CHECK(f.take() == Lines{"one OnUpdate", "one OnDisable", "one OnDestroy", "two OnCreate", "two OnEnable"});
    CHECK(f.scene().path() == "res://two.scene");
    CHECK(f.world->objectCount() == 1);
}

TEST_CASE("a failed scene change keeps the current scene running") {
    SceneFixture f;
    f.frame();
    for (const char* path : {"res://broken.scene", "res://missing.scene"}) {
        f.take();
        f.world->requestScene(path);
        f.frame(0);
        CHECK(f.log->contains(path));
        CHECK(f.take() == Lines{"one OnUpdate"});
        CHECK(f.scene().path() == "res://one.scene");
    }
}

TEST_CASE("the last scene requested in a frame wins, with a warning") {
    SceneFixture f;
    f.world->requestScene("res://missing.scene");
    f.world->requestScene("res://two.scene");
    f.frame();
    CHECK(f.scene().path() == "res://two.scene");
    CHECK(f.log->warningCount() == 1);
    CHECK(f.log->errorCount() == 0);
}

TEST_CASE("repeated scene changes leave no objects, components, or assets behind") {
    SceneFixture f;
    for (int i = 0; i < 20; ++i) {
        f.world->requestScene(i % 2 ? "res://one.scene" : "res://two.scene");
        f.frame();
        CHECK(f.world->objectCount() == 1);
        CHECK(f.world->componentCount() == 2);
        CHECK(f.assets.loadedCount() == 0);
    }
}

TEST_CASE("requesting a scene from a callback is safe") {
    SceneFixture f;
    auto* recorder = f.scene().find("one")->getComponent<Recorder>();
    recorder->hook = [&](const std::string& callback) {
        if (callback == "OnUpdate") {
            f.world->requestScene("res://two.scene");
        }
    };
    f.frame();
    CHECK(f.scene().find("two"));
    CHECK_FALSE(f.scene().find("one"));
}
