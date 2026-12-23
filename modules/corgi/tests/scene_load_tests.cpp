#include "mutt/corgi/scene_service.h"
#include "world_fixture.h"

using namespace mutt;
using namespace mutt::corgi;
using namespace mutt::corgi::test;

namespace {

std::string sceneWith(const std::string& name) {
    return R"({"format": "mutt.scene", "version": 1, "objects": [{"id": "0000000000000001", "name": ")" + name +
           R"(", "components": [{"id": "0000000000000002", "type": "Recorder"}]}]})";
}

struct Loading : Fixture {
    Loading() {
        write("first.scene", sceneWith("First"));
        write("second.scene", sceneWith("Second"));
        write("third.scene", sceneWith("Third"));
        write("broken.scene", "{");
        write("invalid.scene", R"({"format": "mutt.scene", "version": 1, "objects": [{"name": "No ID"}]})");
        REQUIRE(assets.openIndex(labrador::IndexSource::Scan).ok());
        REQUIRE(world->loadScene("res://first.scene").ok());
        frame();
        take();
    }
    // The engine does the first part in its own system.
    void next(int frames = 1) {
        for (int i = 0; i < frames; ++i) {
            world->updateLoading();
            frame();
        }
    }
};

}  // namespace

TEST_CASE("a scene appears once it has loaded in the background") {
    Loading f;
    const auto load = f.world->loadSceneAsync("res://second.scene");
    CHECK_FALSE(load->isReady());
    CHECK(f.scene().path() == "res://first.scene");
    f.next(10);
    CHECK(f.scene().path() == "res://second.scene");
    CHECK(f.scene().find("Second"));
    CHECK(load->isReady());
    CHECK(load->progress() == 1.0f);
    CHECK_FALSE(load->error());
}

TEST_CASE("a scene that is not activated waits, while the current one runs") {
    Loading f;
    const auto load = f.world->loadSceneAsync("res://second.scene", false);
    f.next(10);
    CHECK(load->isReady());
    CHECK(f.scene().path() == "res://first.scene");
    f.take();
    f.next();
    CHECK(f.take() == Lines{"First OnFixedUpdate", "First OnUpdate"});

    load->activate();
    f.next();
    CHECK(f.scene().path() == "res://second.scene");
}

TEST_CASE("a load in the background that fails gives a reason and keeps the current scene") {
    Loading f;
    for (const char* path : {"res://broken.scene", "res://missing.scene", "res://invalid.scene"}) {
        INFO(path);
        const auto load = f.world->loadSceneAsync(path);
        f.next(10);
        REQUIRE(load->error());
        CHECK(load->error()->find(path) != std::string::npos);
        CHECK_FALSE(load->isReady());
        CHECK(f.scene().path() == "res://first.scene");
    }
    const auto load = f.world->loadSceneAsync("res://second.scene");
    f.next(10);
    CHECK(f.scene().path() == "res://second.scene");
}

TEST_CASE("another request to change scene cancels a load in the background") {
    Loading f;
    const auto first = f.world->loadSceneAsync("res://second.scene");
    const auto second = f.world->loadSceneAsync("res://third.scene");
    REQUIRE(first->error());
    CHECK(first->error()->find("cancelled") != std::string::npos);
    f.next(10);
    CHECK(f.scene().path() == "res://third.scene");
    CHECK_FALSE(second->error());

    const auto third = f.world->loadSceneAsync("res://second.scene", false);
    f.next(10);
    f.world->requestScene("res://first.scene");
    third->activate();  // too late
    f.next(10);
    CHECK(third->error());
    CHECK(f.scene().path() == "res://first.scene");
}

TEST_CASE("a world can end while a scene loads") {
    Loading f;
    const auto load = f.world->loadSceneAsync("res://second.scene");
    f.world.reset();
    CHECK(load->error());
    f.assets.updateLoading();
}
