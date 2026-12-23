#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <functional>

#include "mutt/basenji/assert.h"
#include "mutt/corgi/corgi_module.h"
#include "mutt/corgi/game_object.h"
#include "mutt/vizsla/input_service.h"
#include "mutt/vizsla/vizsla_module.h"

using namespace mutt;
using namespace mutt::vizsla;
using namespace mutt::newfoundland;
using Catch::Approx;
using corgi::Phase;

namespace {

constexpr const char* section = R"({
  "deadZone": 0.2,
  "actions": {
    "jump": {"type": "button", "bindings": ["key:Space", "pad:South", "mouse:Left", "pad:RightTrigger"]},
    "move": {"type": "axis", "bindings": [{"negative": "key:A", "positive": "key:D"}, "pad:LeftStickX"]},
    "climb": {"type": "axis", "bindings": ["pad:LeftStickY"]},
    "aim": {"type": "vector", "bindings": ["pad:LeftStick", "pad:RightStick"]}
  }
})";

// Calls a function in a phase, as a component would.
class Probe final : public corgi::System {
public:
    Probe(Phase phase, std::function<void()> function) : phase_(phase), function_(std::move(function)) {}
    Phase phase() const override { return phase_; }
    void run(corgi::World&, const corgi::FrameTime&) override { function_(); }

private:
    Phase phase_;
    std::function<void()> function_;
};

struct Scene {
    NullPlatform platform;
    collie::TypeRegistry registry;
    VizslaModule module{platform};
    std::unique_ptr<labrador::AssetManager> assets;
    std::unique_ptr<corgi::World> world;
    double accumulator = 0.0;
    corgi::FrameTime time;

    Scene() {
        basenji::setMainThread();
        corgi::CorgiModule core;
        core.registerTypes(registry);
        module.registerTypes(registry);
        REQUIRE(registry.finish().ok());
        assets = std::make_unique<labrador::AssetManager>(platform.files(), labrador::AssetFolders{});
        REQUIRE(module.configure(*collie::parse(section)).ok());
        world = std::make_unique<corgi::World>(registry, *assets);
        module.addSystems(*world);
    }
    InputService& input() { return *world->service<InputService>(); }

    // Fixed steps run at 60 per second.
    void frame(double delta = 1.0 / 60.0) {
        platform.pumpEvents();
        world->runPhase(Phase::Input, time);
        if (!time.paused) {
            accumulator += delta;
        }
        while (accumulator + 1e-9 >= 1.0 / 60.0) {
            accumulator -= 1.0 / 60.0;
            world->runPhase(Phase::FixedUpdate, time);
            world->runPhase(Phase::Physics, time);
            world->runPhase(Phase::PhysicsEvents, time);
        }
        world->runPhase(Phase::Update, time);
    }
    void stick(GamepadAxis x, float valueX, GamepadAxis y, float valueY, GamepadId pad = 1) {
        platform.push(GamepadAxisEvent{pad, x, valueX});
        platform.push(GamepadAxisEvent{pad, y, valueY});
    }
};

std::string problem(const char* text) {
    const auto settings = readInputSettings(*collie::parse(text));
    return settings ? std::string() : settings.error().text();
}

}  // namespace

TEST_CASE("press, hold, and release are seen for every device") {
    Scene scene;
    const std::pair<PlatformEvent, PlatformEvent> events = GENERATE(
        std::pair<PlatformEvent, PlatformEvent>{KeyEvent{Key::Space, true}, KeyEvent{Key::Space, false}},
        std::pair<PlatformEvent, PlatformEvent>{MouseButtonEvent{MouseButton::Left, true},
                                                MouseButtonEvent{MouseButton::Left, false}},
        std::pair<PlatformEvent, PlatformEvent>{GamepadButtonEvent{3, GamepadButton::South, true},
                                                GamepadButtonEvent{3, GamepadButton::South, false}},
        std::pair<PlatformEvent, PlatformEvent>{GamepadAxisEvent{1, GamepadAxis::RightTrigger, 0.6f},
                                                GamepadAxisEvent{1, GamepadAxis::RightTrigger, 0.4f}});
    const auto state = [&] {
        return std::vector<bool>{*scene.input().isDown("jump"), *scene.input().wasPressed("jump"),
                                 *scene.input().wasReleased("jump")};
    };
    scene.frame();
    CHECK(state() == std::vector<bool>{false, false, false});
    scene.platform.push(events.first);
    scene.frame();
    CHECK(state() == std::vector<bool>{true, true, false});
    scene.frame();
    CHECK(state() == std::vector<bool>{true, false, false});
    scene.platform.push(events.second);
    scene.frame();
    CHECK(state() == std::vector<bool>{false, false, true});
    scene.frame();
    CHECK(state() == std::vector<bool>{false, false, false});
}

TEST_CASE("one press is seen exactly once in fixed updates at any frame rate") {
    const double rate = GENERATE(30.0, 60.0, 144.0);
    Scene scene;
    int fixedPresses = 0;
    int framePresses = 0;
    int eventPresses = 0;
    scene.world->addSystem<Probe>(Phase::FixedUpdate,
                                  [&] { fixedPresses += *scene.input().wasPressed("jump") ? 1 : 0; });
    scene.world->addSystem<Probe>(Phase::PhysicsEvents,
                                  [&] { eventPresses += *scene.input().wasPressed("jump") ? 1 : 0; });
    scene.world->addSystem<Probe>(Phase::Update, [&] { framePresses += *scene.input().wasPressed("jump") ? 1 : 0; });
    constexpr int presses = 7;
    for (int i = 0; i < presses; ++i) {
        // Different offsets from the fixed steps.
        for (int frame = 0; frame < 10 + i; ++frame) {
            scene.frame(1.0 / rate);
        }
        scene.platform.push(KeyEvent{Key::Space, true});
        for (int frame = 0; frame < 8; ++frame) {
            scene.frame(1.0 / rate);
        }
        scene.platform.push(KeyEvent{Key::Space, false});
    }
    CHECK(fixedPresses == presses);
    CHECK(eventPresses == presses);
    CHECK(framePresses == presses);
}

TEST_CASE("a press and release within one frame still counts") {
    Scene scene;
    scene.platform.push(KeyEvent{Key::Space, true});
    scene.platform.push(KeyEvent{Key::Space, false});
    scene.frame();
    CHECK(*scene.input().wasPressed("jump"));
    CHECK(*scene.input().wasReleased("jump"));
    CHECK_FALSE(*scene.input().isDown("jump"));
}

TEST_CASE("a second binding does not press an action that is already held") {
    Scene scene;
    scene.platform.push(KeyEvent{Key::Space, true});
    scene.frame();
    scene.platform.push(GamepadButtonEvent{1, GamepadButton::South, true});
    scene.frame();
    CHECK_FALSE(*scene.input().wasPressed("jump"));
    scene.platform.push(KeyEvent{Key::Space, false});
    scene.frame();
    CHECK(*scene.input().isDown("jump"));
    CHECK_FALSE(*scene.input().wasReleased("jump"));
}

TEST_CASE("a press during a pause does not reach fixed updates afterwards") {
    Scene scene;
    int fixedPresses = 0;
    scene.world->addSystem<Probe>(Phase::FixedUpdate,
                                  [&] { fixedPresses += *scene.input().wasPressed("jump") ? 1 : 0; });
    scene.time.paused = true;
    scene.platform.push(KeyEvent{Key::Space, true});
    scene.frame();
    CHECK(*scene.input().wasPressed("jump"));
    scene.time.paused = false;
    scene.frame();
    CHECK(fixedPresses == 0);
    CHECK(*scene.input().isDown("jump"));
}

TEST_CASE("the axis value furthest from zero wins") {
    Scene scene;
    scene.platform.push(KeyEvent{Key::A, true});
    scene.frame();
    CHECK(*scene.input().axis("move") == -1.0f);
    scene.platform.push(KeyEvent{Key::D, true});
    scene.stick(GamepadAxis::LeftStickX, 0.6f, GamepadAxis::LeftStickY, 0.0f);
    scene.frame();
    CHECK(*scene.input().axis("move") == Approx(0.5f));
    scene.platform.push(KeyEvent{Key::D, false});
    scene.frame();
    CHECK(*scene.input().axis("move") == -1.0f);
}

TEST_CASE("sticks start from zero at the edge of a circular dead zone") {
    Scene scene;
    const auto aim = [&](float x, float y) {
        scene.stick(GamepadAxis::RightStickX, x, GamepadAxis::RightStickY, y);
        scene.frame();
        return *scene.input().vector("aim");
    };
    CHECK(aim(0.1f, 0.1f) == Vec2{});
    CHECK(aim(0.0f, 0.2f) == Vec2{});
    CHECK(aim(0.0f, 0.21f).y == Approx(0.0125f));
    // Outside the circle, although each part is inside the dead zone.
    CHECK(length(aim(0.18f, 0.18f)) > 0.0f);
    CHECK(aim(0.6f, 0.0f).x == Approx(0.5f));
    CHECK(aim(0.0f, -1.0f).y == Approx(-1.0f));
    CHECK(length(aim(1.0f, 1.0f)) == Approx(1.0f));
}

TEST_CASE("the longest vector of all gamepads wins") {
    Scene scene;
    scene.stick(GamepadAxis::LeftStickX, 0.5f, GamepadAxis::LeftStickY, 0.0f, 1);
    scene.stick(GamepadAxis::RightStickX, 0.0f, GamepadAxis::RightStickY, 0.9f, 2);
    scene.frame();
    CHECK(scene.input().vector("aim")->x == 0.0f);
    CHECK(scene.input().vector("aim")->y == Approx(0.875f));
}

TEST_CASE("mouse movement adds up until it is read") {
    Scene scene;
    Vec2 fixedDelta;
    float fixedWheel = 0.0f;
    scene.world->addSystem<Probe>(Phase::FixedUpdate, [&] {
        fixedDelta += scene.input().mouseDelta();
        fixedWheel += scene.input().mouseWheel();
    });
    for (int i = 1; i <= 3; ++i) {
        const auto step = static_cast<float>(i);
        scene.platform.push(MouseMoveEvent{{step * 10, 5}, {10, 0}});
        scene.platform.push(MouseWheelEvent{{0, 1}});
        scene.frame(1.0 / 180.0);
        CHECK(scene.input().mousePosition() == Vec2{step * 10, 5});
        CHECK(scene.input().mouseDelta() == Vec2{10, 0});
        CHECK(scene.input().mouseWheel() == 1.0f);
    }
    CHECK(fixedDelta == Vec2{30, 0});
    CHECK(fixedWheel == 3.0f);
}

TEST_CASE("unplugging a gamepad releases what is held on it, and plugging it in again restores control") {
    Scene scene;
    scene.platform.push(GamepadButtonEvent{1, GamepadButton::South, true});
    scene.platform.push(GamepadAxisEvent{1, GamepadAxis::LeftStickX, 1.0f});
    scene.platform.push(GamepadAxisEvent{2, GamepadAxis::LeftStickX, -0.5f});
    scene.frame();
    CHECK(scene.input().isDown("jump").value());
    CHECK(scene.input().axis("move").value() > 0.9f);

    scene.platform.push(GamepadDisconnectedEvent{1});
    scene.frame();
    CHECK_FALSE(scene.input().isDown("jump").value());
    CHECK(scene.input().wasReleased("jump").value());
    CHECK(scene.input().axis("move").value() < 0.0f);  // the other gamepad still counts

    // SDL gives it a new number.
    scene.platform.push(GamepadButtonEvent{3, GamepadButton::South, true});
    scene.frame();
    CHECK(scene.input().wasPressed("jump").value());
}

TEST_CASE("unknown actions and actions of another type are errors") {
    Scene scene;
    CHECK_THAT(scene.input().wasPressed("nope").error().text(), Catch::Matchers::ContainsSubstring("\"nope\""));
    CHECK_THAT(scene.input().axis("jump").error().text(),
               Catch::Matchers::ContainsSubstring("is a button, not an axis"));
}

TEST_CASE("mistakes in the project file name the action") {
    using Catch::Matchers::ContainsSubstring;
    CHECK(problem("{}") == "");
    CHECK_THAT(problem(R"({"actions": {"jump": {"type": "button", "bindings": ["key:Spcae"]}}})"),
               ContainsSubstring("\"jump\"") && ContainsSubstring("key:Spcae"));
    CHECK_THAT(problem(R"({"actions": {"jump": {"type": "botton", "bindings": []}}})"), ContainsSubstring("\"jump\""));
    CHECK_THAT(problem(R"({"actions": {"aim": {"type": "vector", "bindings": ["key:A"]}}})"),
               ContainsSubstring("not a stick"));
    CHECK_THAT(problem(R"({"actions": {"jump": {"type": "button", "bindings": ["pad:LeftStickX"]}}})"),
               ContainsSubstring("axis"));
    CHECK_THAT(problem(R"({"deadZone": 1})"), ContainsSubstring("deadZone"));
}
