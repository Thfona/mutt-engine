#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include "mutt/terrier/callback_recorder.h"
#include "mutt/terrier/headless_engine.h"

using namespace mutt;
using namespace mutt::terrier;

namespace {

constexpr const char* level = R"({"format": "mutt.scene", "version": 1, "objects": [
  {"id": "0000000000000001", "name": "Player", "components": [
    {"id": "0000000000000011", "type": "CallbackRecorder"}]},
  {"id": "0000000000000002", "name": "Hidden", "active": false, "components": [
    {"id": "0000000000000012", "type": "CallbackRecorder"}]}]})";
constexpr const char* empty = R"({"format": "mutt.scene", "version": 1, "objects": []})";

HeadlessOptions projectWith(CallbackRecorder& recorder) {
    HeadlessOptions options;
    options.files = {{"level.scene", level}, {"empty.scene", empty}};
    options.modules.push_back(recorder.module());
    return options;
}

using Lines = std::vector<std::string>;

}  // namespace

TEST_CASE("a scene loads and runs its whole lifecycle without a window") {
    CallbackRecorder recorder;
    HeadlessEngine engine(projectWith(recorder));
    engine.loadScene("res://level.scene");
    CHECK(recorder.take() == Lines{"Player OnCreate", "Hidden OnCreate", "Player OnEnable"});

    recorder.recordPhases(engine.world());
    engine.run(1, 2.0 / 60.0);
    CHECK(recorder.take() ==
          Lines{"[Input]", "[Start]", "Player OnStart", "[FixedUpdate]", "Player OnFixedUpdate", "[Physics]",
                "[PhysicsEvents]", "[FixedUpdate]", "Player OnFixedUpdate", "[Physics]", "[PhysicsEvents]", "[Update]",
                "Player OnUpdate", "[Animation]", "[Camera]", "[Structure]", "[Render]"});

    engine.world().setPhaseObserver({});
    engine.find("Player")->setActive(false);
    engine.find("Hidden")->setActive(true);
    engine.run(1);
    CHECK(recorder.take() ==
          Lines{"Player OnDisable", "Hidden OnEnable", "Hidden OnStart", "Hidden OnFixedUpdate", "Hidden OnUpdate"});

    engine.world().requestScene("res://empty.scene");
    engine.run(1);
    CHECK(recorder.take() == Lines{"Hidden OnFixedUpdate", "Hidden OnUpdate", "Player OnDestroy", "Hidden OnDisable",
                                   "Hidden OnDestroy"});
    CHECK(engine.world().objectCount() == 0);
    CHECK(engine.log().errorCount() == 0);
}

TEST_CASE("destroying the engine ends the scene that is running") {
    CallbackRecorder recorder;
    {
        HeadlessEngine engine(projectWith(recorder));
        engine.loadScene("res://level.scene");
        engine.run(1);
        recorder.take();
    }
    CHECK(recorder.take() == Lines{"Player OnDisable", "Player OnDestroy", "Hidden OnDestroy"});
}

TEST_CASE("a project that cannot start gives the reason") {
    const auto start = [](const std::string& project) {
        HeadlessOptions options;
        options.files = {{"project.mutt", project}};
        const HeadlessEngine engine(std::move(options));
    };
    CHECK_THROWS_WITH(start("{}"), Catch::Matchers::ContainsSubstring("invalid project"));
    CHECK_THROWS_WITH(start(R"({"format": "mutt.project", "version": 1, "name": "x",
                               "sections": {"time": {"fixedRate": "fast"}}})"),
                      Catch::Matchers::ContainsSubstring("time: fixedRate"));
    CHECK_THROWS_WITH(start(R"({"format": "mutt.project", "version": 99, "name": "x"})"),
                      Catch::Matchers::ContainsSubstring("99"));
}

TEST_CASE("closing the window ends the game after the frame") {
    HeadlessEngine engine;
    engine.run(1);
    CHECK_FALSE(engine.quitRequested());
    engine.platform().push(newfoundland::QuitEvent{});
    engine.run(1);
    CHECK(engine.quitRequested());
}
