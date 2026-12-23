#include "mutt/greyhound/game_loop.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <limits>

#include "mutt/basenji/assert.h"
#include "mutt/corgi/corgi_module.h"
#include "mutt/greyhound/greyhound_module.h"

using namespace mutt;
using namespace mutt::corgi;
using namespace mutt::greyhound;

namespace {

class Mover final : public Component {
public:
    int updates = 0;
    int fixedUpdates = 0;
    float lastDelta = -1.0f;
    bool pauseInUpdate = false;

protected:
    void OnFixedUpdate(float) override { ++fixedUpdates; }
    void OnUpdate(float delta) override {
        ++updates;
        lastDelta = delta;
        const Vec2 position = transform().position();
        transform().setPosition({position.x + 3.0f * delta, 0});
        if (pauseInUpdate) {
            world().service<TimeService>()->setPaused(true);
        }
    }
};

struct Fixture {
    std::unique_ptr<newfoundland::NullPlatform> platform = newfoundland::createNullPlatform();
    collie::TypeRegistry registry;
    labrador::AssetManager assets{platform->files(), {}};
    GreyhoundModule module;
    std::unique_ptr<World> world;
    GameLoop loop{*platform};

    explicit Fixture(const std::string& settings = "{}") {
        basenji::setMainThread();
        CorgiModule().registerTypes(registry);
        module.registerTypes(registry);
        registry.component<Mover>("Mover");
        REQUIRE(registry.finish().ok());
        REQUIRE(module.configure(collie::parse(settings).value()).ok());
        world = std::make_unique<World>(registry, assets);
        module.addSystems(*world);
    }
    Mover* add(const std::string& name) { return world->scene().createObject(name)->addComponent<Mover>(); }
    TimeService& time() { return *world->service<TimeService>(); }
    int run(int frames, double seconds) {
        int steps = 0;
        for (int i = 0; i < frames; ++i) {
            steps += loop.runFrame(*world, seconds).fixedSteps;
        }
        return steps;
    }
};

}  // namespace

TEST_CASE("phases run in the documented order, with the fixed step repeated") {
    Fixture f;
    std::vector<Phase> phases;
    f.world->setPhaseObserver([&](Phase phase) { phases.push_back(phase); });
    f.run(2, 2.0 / 60.0);
    std::vector<Phase> frame = {Phase::Input,       Phase::Start,   Phase::FixedUpdate,   Phase::Physics,
                                Phase::PhysicsEvents, Phase::FixedUpdate, Phase::Physics, Phase::PhysicsEvents,
                                Phase::Update,      Phase::Animation, Phase::Camera,      Phase::Structure,
                                Phase::Render};
    std::vector<Phase> expected = frame;
    expected.insert(expected.end(), frame.begin(), frame.end());
    CHECK(phases == expected);
}

TEST_CASE("the number of fixed steps matches the elapsed time at any frame rate") {
    CHECK(Fixture().run(600, 1.0 / 60.0) == 600);
    CHECK(Fixture().run(300, 1.0 / 30.0) == 600);
    CHECK(Fixture().run(1440, 1.0 / 144.0) == 600);
    CHECK(Fixture(R"({"fixedRate": 50})").run(100, 0.1) == 500);
}

TEST_CASE("after a stall the steps stop at the limit and the rest of the time is dropped") {
    Fixture f;
    CHECK(f.run(1, 10.0) == 8);
    CHECK(f.time().delta() == Catch::Approx(0.25f));
    CHECK(f.time().droppedTime() == Catch::Approx(0.25 - 8.0 / 60.0));
    CHECK(f.run(1, 0.0) == 0);
    CHECK(f.run(1, 1.0 / 60.0) == 1);
}

TEST_CASE("an object moves the same distance at 30 and 144 frames per second") {
    const auto distanceAt = [](int rate) {
        Fixture f;
        Mover* mover = f.add("a");
        f.run(1, 0.0);
        f.run(rate * 2, 1.0 / rate);
        return mover->transform().position().x;
    };
    CHECK(distanceAt(30) == Catch::Approx(6.0f).epsilon(1e-4));
    CHECK(distanceAt(144) == Catch::Approx(6.0f).epsilon(1e-4));
}

TEST_CASE("while paused only marked objects update, and resuming causes no jump") {
    Fixture f;
    Mover* game = f.add("game");
    Mover* menu = f.add("menu");
    menu->gameObject().setRunWhilePaused(true);
    f.run(2, 1.0 / 60.0);
    const int updates = game->updates;
    const int fixedUpdates = game->fixedUpdates;
    const double elapsed = f.time().elapsed();

    f.time().setPaused(true);
    CHECK_FALSE(f.time().paused());
    CHECK(f.run(100, 1.0 / 60.0) == 0);
    CHECK(f.time().paused());
    CHECK(f.time().delta() == 0.0f);
    CHECK(game->updates == updates);
    CHECK(menu->updates == updates + 100);
    CHECK(menu->lastDelta == Catch::Approx(1.0f / 60.0f));
    CHECK(f.time().elapsed() == elapsed);

    f.time().setPaused(false);
    CHECK(f.run(1, 1.0 / 60.0) == 1);
    CHECK(game->fixedUpdates == fixedUpdates + 1);
}

TEST_CASE("a pause requested during a frame does not split it") {
    Fixture f;
    Mover* first = f.add("first");
    Mover* second = f.add("second");
    f.run(1, 1.0 / 60.0);
    first->pauseInUpdate = true;
    f.run(1, 1.0 / 60.0);
    CHECK(second->updates == 1);
    f.run(1, 1.0 / 60.0);
    CHECK(second->updates == 1);
}

TEST_CASE("time can be scaled, and stopped, but not reversed") {
    Fixture f;
    Mover* mover = f.add("a");
    f.run(1, 0.0);
    REQUIRE(f.time().setTimeScale(0.5f).ok());
    CHECK(f.run(60, 1.0 / 60.0) == 30);
    CHECK(mover->transform().position().x == Catch::Approx(1.5f));
    REQUIRE(f.time().setTimeScale(0.0f).ok());
    CHECK(f.run(60, 1.0 / 60.0) == 0);
    CHECK_FALSE(f.time().setTimeScale(-1.0f).ok());
    CHECK_FALSE(f.time().setTimeScale(std::numeric_limits<float>::quiet_NaN()).ok());
}

TEST_CASE("the interpolation factor is the rest of a fixed step") {
    Fixture f;
    f.run(1, 1.5 / 60.0);
    CHECK(f.world->frameTime().alpha == Catch::Approx(0.5f));
}

TEST_CASE("closing the window and Game.quit both end the game after the frame") {
    Fixture f;
    CHECK_FALSE(f.loop.runFrame(*f.world, 0.0).quit);
    f.platform->push(newfoundland::QuitEvent{});
    CHECK(f.loop.runFrame(*f.world, 0.0).quit);
    CHECK_FALSE(f.loop.runFrame(*f.world, 0.0).quit);
    f.world->service<GameService>()->quit();
    CHECK(f.loop.runFrame(*f.world, 0.0).quit);
}

TEST_CASE("invalid time settings are refused") {
    collie::TypeRegistry registry;
    GreyhoundModule module;
    module.registerTypes(registry);
    REQUIRE(registry.finish().ok());
    CHECK_FALSE(module.configure(collie::parse(R"({"fixedRate": "fast"})").value()).ok());
}
