#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <filesystem>
#include <functional>

#include "mutt/basenji/assert.h"
#include "mutt/basenji/id.h"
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
    std::string user;

    // The user folder keeps what the player has changed.
    explicit Scene(const char* settings = section, std::string userFolder = {}) : user(std::move(userFolder)) {
        basenji::setMainThread();
        corgi::CorgiModule core;
        core.registerTypes(registry);
        module.registerTypes(registry);
        const auto finished = registry.finish();
        INFO((finished ? std::string() : finished.error().text()));
        REQUIRE(finished.ok());
        assets = std::make_unique<labrador::AssetManager>(platform.files(), labrador::AssetFolders{{}, user});
        REQUIRE(module.configure(*collie::parse(settings)).ok());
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
    void key(Key key, bool down) {
        platform.push(KeyEvent{key, down});
        frame();
    }
    // Something that owns contexts and listens, as a script would.
    Handle<corgi::Component> owner(const char* name = "Owner") {
        corgi::GameObject& object = *world->scene().createObject(name);
        world->runPhase(Phase::Structure, time);
        return object.transform().handle();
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

// --- Contexts ---

namespace {

constexpr const char* contexts = R"({
  "actions": {
    "jump": {"type": "button", "bindings": ["key:Space"]},
    "fire": {"type": "button", "bindings": ["key:F", "mouse:Left"]},
    "move": {"type": "axis", "bindings": [{"negative": "key:A", "positive": "key:D"}, "pad:LeftStickX"]}
  },
  "contexts": {
    "vehicle": {"actions": {"brake": {"type": "button", "bindings": ["key:Space"]},
                            "move": {"type": "axis", "bindings": ["pad:RightStickX"]}}},
    "photo": {"blocks": "all", "actions": {"shoot": {"type": "button", "bindings": ["key:P"]}}},
    "radio": {"blocks": "nothing", "actions": {"talk": {"type": "button", "bindings": ["key:F"]}}}
  }
})";

// Remembers what it was called with. The text is empty for a call without one.
class Recorder final : public collie::Callback {
public:
    explicit Recorder(std::vector<std::string>& calls) : calls_(calls) {}
    void call(collie::ComponentRef, const collie::VarList& arguments) const override {
        const auto* text = arguments.at(0).get<std::string>();
        calls_.push_back(text ? *text : "");
    }

private:
    std::vector<std::string>& calls_;
};

struct Listening : Scene {
    std::vector<std::string> calls;
    Handle<corgi::Component> script;
    explicit Listening(const char* settings = section) : Scene(settings), script(owner()) {}
    void listen(ListenOptions options = {}) {
        REQUIRE(input().listen(script, std::move(options), std::make_shared<Recorder>(calls)).ok());
    }
};

// A folder that is deleted afterwards.
struct TemporaryFolder {
    std::string path =
        (std::filesystem::temp_directory_path() / ("mutt-input-" + Id64::random().toString())).generic_string();
    ~TemporaryFolder() {
        std::error_code ignored;
        std::filesystem::remove_all(path, ignored);
    }
};

class FixedFilter final : public InputFilter {
public:
    Decision decision;
    Decision decide(const Pointer&) override { return decision; }
};

}  // namespace

TEST_CASE("a context blocks what it uses, everything, or nothing for the contexts below") {
    Scene scene(contexts);
    const auto script = scene.owner();
    const auto press = [&](const char* context) {
        if (context) {
            REQUIRE(scene.input().pushContext(script, context).ok());
        }
        scene.frame();
        scene.platform.push(KeyEvent{Key::Space, true});
        scene.platform.push(KeyEvent{Key::F, true});
        scene.frame();
        std::string pressed;
        for (const char* action : {"jump", "brake", "fire", "talk"}) {
            pressed += *scene.input().isDown(action) ? std::string(action) + " " : "";
        }
        scene.platform.push(KeyEvent{Key::Space, false});
        scene.platform.push(KeyEvent{Key::F, false});
        scene.frame();
        if (context) {
            REQUIRE(scene.input().popContext(script, context).ok());
        }
        return pressed;
    };
    CHECK(press(nullptr) == "jump fire ");
    CHECK(press("vehicle") == "brake fire ");
    CHECK(press("photo") == "");
    CHECK(press("radio") == "jump fire talk ");
    CHECK(press(nullptr) == "jump fire ");
}

TEST_CASE("a key that is held while the context changes counts only after it was released") {
    Scene scene(contexts);
    const auto script = scene.owner();
    scene.key(Key::Space, true);
    REQUIRE(*scene.input().isDown("jump"));

    REQUIRE(scene.input().pushContext(script, "vehicle").ok());
    CHECK(*scene.input().isDown("jump"));  // the frame ends as it began
    scene.frame();
    CHECK_FALSE(*scene.input().isDown("jump"));
    CHECK(*scene.input().wasReleased("jump"));
    CHECK_FALSE(*scene.input().isDown("brake"));

    scene.key(Key::Space, false);
    scene.key(Key::Space, true);
    CHECK(*scene.input().wasPressed("brake"));

    REQUIRE(scene.input().popContext(script, "vehicle").ok());
    scene.frame();
    CHECK(*scene.input().wasReleased("brake"));
    CHECK_FALSE(*scene.input().isDown("jump"));
    scene.key(Key::Space, false);
    scene.key(Key::Space, true);
    CHECK(*scene.input().wasPressed("jump"));
}

TEST_CASE("a stick that is held while the context changes must return to the centre") {
    Scene scene(contexts);
    const auto script = scene.owner();
    scene.stick(GamepadAxis::RightStickX, 1.0f, GamepadAxis::RightStickY, 0.0f);
    scene.frame();
    REQUIRE(scene.input().pushContext(script, "vehicle").ok());
    scene.frame();
    CHECK(*scene.input().axis("move") == 0.0f);
    scene.stick(GamepadAxis::RightStickX, 0.0f, GamepadAxis::RightStickY, 0.0f);
    scene.frame();
    scene.stick(GamepadAxis::RightStickX, 1.0f, GamepadAxis::RightStickY, 0.0f);
    scene.frame();
    CHECK(*scene.input().axis("move") == Approx(1.0f));
}

TEST_CASE("the newest context that has an action of a name is asked, and a path names one") {
    Scene scene(contexts);
    const auto script = scene.owner();
    scene.key(Key::D, true);
    CHECK(*scene.input().axis("move") == 1.0f);

    REQUIRE(scene.input().pushContext(script, "vehicle").ok());
    scene.frame();

    CHECK(*scene.input().axis("move") == 0.0f);
    CHECK(*scene.input().axis("default/move") == 1.0f);
    CHECK(scene.input().bindings("vehicle/move")->at(0).binding == "pad:RightStickX");
    CHECK_FALSE(scene.input().axis("vehicle/jump").ok());
}

TEST_CASE("scripts that run after a context was removed still see it until the frame ends") {
    Scene scene(contexts);
    const auto script = scene.owner();
    REQUIRE(scene.input().pushContext(script, "vehicle").ok());
    scene.frame();
    scene.stick(GamepadAxis::RightStickX, 1.0f, GamepadAxis::RightStickY, 0.0f);
    scene.frame();
    REQUIRE(*scene.input().axis("move") == Approx(1.0f));

    REQUIRE(scene.input().popContext(script, "vehicle").ok());

    CHECK(*scene.input().axis("move") == Approx(1.0f));
    scene.frame();
    CHECK(*scene.input().axis("move") == 0.0f);
}

TEST_CASE("a context ends with the last script that uses it") {
    Scene scene(contexts);
    const auto first = scene.owner("First");
    const auto second = scene.owner("Second");
    REQUIRE(scene.input().pushContext(first, "photo").ok());
    REQUIRE(scene.input().pushContext(second, "photo").ok());
    const auto reachesGameplay = [&] {
        scene.frame();
        scene.key(Key::Space, true);
        const bool down = *scene.input().isDown("jump");
        scene.key(Key::Space, false);
        return down;
    };
    CHECK_FALSE(reachesGameplay());
    scene.world->scene().find("First")->destroy();
    scene.world->runPhase(Phase::Structure, scene.time);
    CHECK_FALSE(reachesGameplay());
    scene.world->scene().find("Second")->destroy();
    scene.world->runPhase(Phase::Structure, scene.time);
    CHECK(reachesGameplay());
}

TEST_CASE("only contexts of the project can be turned on") {
    using Catch::Matchers::ContainsSubstring;
    Scene scene(contexts);
    const auto script = scene.owner();
    CHECK_THAT(scene.input().pushContext(script, "boat").error().text(), ContainsSubstring("\"boat\""));
    CHECK_FALSE(scene.input().pushContext(script, "default").ok());
    CHECK_FALSE(scene.input().pushContext(script, "ui").ok());
    CHECK_FALSE(scene.input().pushContext({}, "vehicle").ok());
    CHECK_THAT(problem(R"({"contexts": {"boat": {"blocks": "some"}}})"),
               ContainsSubstring("\"boat\"") && ContainsSubstring("blocks"));
    CHECK_THAT(problem(R"({"contexts": {"default": {"actions": {}}}})"), ContainsSubstring("default"));
    CHECK_THAT(problem(R"({"contexts": {"ui": {"actions": {"uiUp": {"type": "axis", "bindings": []}}}}})"),
               ContainsSubstring("uiUp"));
}

TEST_CASE("the filter of the UI keeps the pointer or everything from gameplay") {
    Scene scene(contexts);
    FixedFilter filter;
    scene.input().setFilter(&filter);
    const auto press = [&](InputFilter::Decision decision) {
        filter.decision = decision;
        scene.frame();
        scene.platform.push(MouseButtonEvent{MouseButton::Left, true});
        scene.platform.push(MouseMoveEvent{{5, 5}, {5, 5}});
        scene.platform.push(MouseWheelEvent{{0, 1}});
        scene.platform.push(KeyEvent{Key::Space, true});
        scene.frame();
        std::string seen;
        seen += *scene.input().isDown("fire") ? "fire " : "";
        seen += *scene.input().isDown("jump") ? "jump " : "";
        seen += *scene.input().isDown("uiAccept") ? "accept " : "";
        seen += scene.input().mouseWheel() != 0 ? "wheel " : "";
        seen += scene.input().mouseDelta() != Vec2{} ? "move" : "";
        scene.platform.push(MouseButtonEvent{MouseButton::Left, false});
        scene.platform.push(KeyEvent{Key::Space, false});
        scene.frame();
        return seen;
    };
    CHECK(press({}) == "fire jump wheel move");
    CHECK(press({.uiActive = true}) == "fire accept wheel move");
    CHECK(press({.blockPointer = true}) == "jump move");
    CHECK(press({.uiActive = true, .blockAll = true}) == "accept ");
}

TEST_CASE("while the player types, keys edit text and press no action") {
    class Field final : public InputFilter {
    public:
        std::string text;
        std::string keys;
        Composition composition;
        Decision decide(const Pointer&) override { return {.uiActive = true, .typing = true}; }
        void write(const std::string& added) override { text += added; }
        void compose(const Composition& changed) override { composition = changed; }
        void edit(const TextKey& key) override {
            keys += key.kind == TextKey::Kind::Left ? "left" : key.kind == TextKey::Kind::Copy ? "copy" : "other";
            keys += key.word ? "+word" : "";
            keys += key.select ? "+select" : "";
            keys += " ";
        }
    };
    Scene scene(contexts);
    Field field;
    scene.input().setFilter(&field);
    scene.frame();

    scene.platform.push(KeyEvent{Key::Space, true});
    scene.platform.push(TextInputEvent{" a"});
    scene.platform.push(KeyEvent{Key::LeftShift, true});
    scene.platform.push(KeyEvent{Key::LeftCtrl, true});
    scene.platform.push(KeyEvent{Key::Left, true});
    scene.platform.push(KeyEvent{Key::LeftShift, false});
    scene.platform.push(KeyEvent{Key::C, true});
    // Two characters of three bytes each, of which the second is being chosen.
    scene.platform.push(TextCompositionEvent{"\xE3\x81\xAF\xE3\x81\xA1", 1, 1});
    scene.frame();

    CHECK_FALSE(*scene.input().isDown("jump"));
    CHECK_FALSE(*scene.input().isDown("uiAccept"));
    CHECK(field.text == " a");
    CHECK(field.keys == "left+word+select copy+word ");
    CHECK(field.composition.start == 3);
    CHECK(field.composition.length == 3);
}

// --- Changing bindings ---

TEST_CASE("a listener hears the next input, which does nothing else") {
    Listening scene;
    scene.key(Key::Space, true);
    scene.listen();
    scene.platform.push(KeyEvent{Key::Space, true, true});  // a key that is held repeats
    scene.frame();
    CHECK(scene.calls.empty());
    scene.key(Key::Space, false);

    scene.platform.push(MouseButtonEvent{MouseButton::Left, true});
    scene.frame();
    CHECK(scene.calls == std::vector<std::string>{"mouse:Left"});
    CHECK_FALSE(*scene.input().isDown("jump"));
    scene.platform.push(MouseButtonEvent{MouseButton::Left, false});
    scene.frame();
    scene.platform.push(MouseButtonEvent{MouseButton::Left, true});
    scene.frame();
    CHECK(*scene.input().wasPressed("jump"));
    CHECK(scene.calls.size() == 1);
}

TEST_CASE("the type of the action decides what a stick gives to a listener") {
    Listening scene;
    const auto [type, expected] = GENERATE(std::pair{ActionType::Button, "pad:LeftStickDown"},
                                           std::pair{ActionType::Axis, "pad:LeftStickY"},
                                           std::pair{ActionType::Vector, "pad:LeftStick"});
    scene.listen(ListenOptions{.type = type, .device = {}, .cancel = {}});
    scene.stick(GamepadAxis::LeftStickX, 0.3f, GamepadAxis::LeftStickY, -0.4f);
    scene.frame();
    CHECK(scene.calls.empty());
    scene.stick(GamepadAxis::LeftStickX, 0.3f, GamepadAxis::LeftStickY, -0.8f);
    scene.frame();
    CHECK(scene.calls == std::vector<std::string>{expected});
    CHECK(*scene.input().vector("aim") == Vec2{});
}

TEST_CASE("a listener can wait for one device, and can be cancelled from any") {
    Listening scene;
    const ListenOptions options{.type = ActionType::Button, .device = "gamepad", .cancel = "key:Escape"};
    scene.listen(options);
    scene.key(Key::Space, true);
    CHECK(scene.calls.empty());
    CHECK(*scene.input().wasPressed("jump"));
    scene.key(Key::Escape, true);
    CHECK(scene.calls == std::vector<std::string>{""});

    scene.listen(options);
    scene.platform.push(GamepadButtonEvent{1, GamepadButton::North, true});
    scene.frame();
    CHECK(scene.calls == std::vector<std::string>{"", "pad:North"});
    CHECK_FALSE(scene.input().listen(scene.script, ListenOptions{ActionType::Button, "wheel", {}}, nullptr).ok());
}

TEST_CASE("a listener ends with its script") {
    Listening scene;
    scene.listen();
    scene.world->scene().find("Owner")->destroy();
    scene.world->runPhase(Phase::Structure, scene.time);
    scene.key(Key::Space, true);
    CHECK(scene.calls.empty());
    CHECK(*scene.input().wasPressed("jump"));
}

TEST_CASE("a changed binding works at once and after a restart, and can be reset") {
    const TemporaryFolder folder{};
    {
        Scene scene(contexts, folder.path);
        REQUIRE(scene.input().rebind("jump", 1, "key:W", {}).ok());
        REQUIRE(scene.input().rebind("default/move", 1, "pad:LeftStickLeft", "negative").ok());
        scene.key(Key::W, true);
        CHECK(*scene.input().wasPressed("jump"));
        scene.key(Key::Space, true);
        CHECK(*scene.input().isDown("jump"));
        scene.key(Key::W, false);
        CHECK_FALSE(*scene.input().isDown("jump"));
    }
    {
        Scene scene(contexts, folder.path);
        CHECK(scene.input().bindings("jump")->at(0).binding == "key:W");
        CHECK(scene.input().bindings("move")->at(0).negative == "pad:LeftStickLeft");
        CHECK(scene.input().bindings("move")->at(0).positive == "key:D");
        scene.stick(GamepadAxis::LeftStickX, -1.0f, GamepadAxis::LeftStickY, 0.0f);
        scene.frame();
        CHECK(*scene.input().axis("move") == Approx(-1.0f));
        REQUIRE(scene.input().resetBindings("jump").ok());
        CHECK(scene.input().bindings("jump")->at(0).binding == "key:Space");
        CHECK(scene.input().bindings("move")->at(0).negative == "pad:LeftStickLeft");
        REQUIRE(scene.input().resetBindings({}).ok());
    }
    Scene scene(contexts, folder.path);
    CHECK(scene.input().bindings("move")->at(0).negative == "key:A");
}

TEST_CASE("saved bindings survive an update of the game, and those that no longer fit are ignored") {
    const TemporaryFolder folder;
    {
        Scene scene(contexts, folder.path);
        REQUIRE(scene.input().rebind("jump", 1, "key:W", {}).ok());
        REQUIRE(scene.input().rebind("fire", 1, "key:G", {}).ok());
        REQUIRE(scene.input().rebind("brake", 1, "key:B", {}).ok());
    }

    // "fire" is another type now, the vehicle is gone, and "crouch" is new.
    Scene scene(R"({"actions": {
        "jump": {"type": "button", "bindings": ["key:Space"]},
        "fire": {"type": "vector", "bindings": ["pad:LeftStick"]},
        "crouch": {"type": "button", "bindings": ["key:C"]}}})", folder.path);

    CHECK(scene.input().bindings("jump")->at(0).binding == "key:W");
    CHECK(scene.input().bindings("fire")->at(0).binding == "pad:LeftStick");
    CHECK(scene.input().bindings("crouch")->at(0).binding == "key:C");
}

TEST_CASE("bindings that do not suit the action are refused") {
    using Catch::Matchers::ContainsSubstring;
    Scene scene;
    CHECK_THAT(scene.input().rebind("jump", 9, "key:W", {}).error().text(), ContainsSubstring("no number 9"));
    CHECK_THAT(scene.input().rebind("jump", 1, "key:Nope", {}).error().text(), ContainsSubstring("key:Nope"));
    CHECK_THAT(scene.input().rebind("jump", 1, "pad:LeftStick", {}).error().text(), ContainsSubstring("vector"));
    CHECK_THAT(scene.input().rebind("jump", 1, "key:W", "negative").error().text(), ContainsSubstring("parts"));
    CHECK_FALSE(scene.input().rebind("nope", 1, "key:W", {}).ok());
    CHECK(scene.input().bindings("jump")->at(0).binding == "key:Space");
}

TEST_CASE("conflicts are found within one context, also between a stick and its directions") {
    Scene scene(contexts);
    using Names = std::vector<std::string>;
    CHECK(*scene.input().conflicts("jump", "key:F") == Names{"fire"});
    CHECK(*scene.input().conflicts("jump", "key:A") == Names{"move"});
    CHECK(*scene.input().conflicts("jump", "pad:LeftStickLeft") == Names{"move"});
    CHECK(*scene.input().conflicts("jump", "pad:LeftStickUp") == Names{});
    CHECK(*scene.input().conflicts("jump", "key:Space") == Names{});
    CHECK(*scene.input().conflicts("jump", "key:P") == Names{});
}

TEST_CASE("inputs are named as on the player's keyboard and gamepad") {
    Scene scene;
    scene.platform.setKeyLabel(Key::Y, "Z");
    scene.platform.setButtonLabel(GamepadButton::South, "Cross");
    CHECK(*scene.input().displayName("key:Y") == "Z");
    CHECK(*scene.input().displayName("key:LeftShift") == "Left Shift");
    CHECK(*scene.input().displayName("mouse:Left") == "Left mouse button");
    CHECK(*scene.input().displayName("pad:South") == "Cross");
    CHECK(*scene.input().displayName("pad:DPadUp") == "D-Pad Up");
    CHECK(*scene.input().displayName("pad:RightStickLeft") == "Right Stick Left");
    CHECK_FALSE(scene.input().displayName("Space").ok());
}

// --- Devices ---

TEST_CASE("losing the focus releases everything, and what is still held must be pressed again") {
    Scene scene;
    scene.platform.push(KeyEvent{Key::Space, true});
    scene.platform.push(GamepadButtonEvent{1, GamepadButton::South, true});
    scene.frame();
    REQUIRE(*scene.input().isDown("jump"));

    scene.platform.push(WindowFocusEvent{false});
    scene.platform.push(MouseMoveEvent{{9, 9}, {3, 3}});
    scene.platform.push(MouseWheelEvent{{0, 1}});
    scene.frame();
    CHECK(*scene.input().wasReleased("jump"));
    CHECK(scene.input().mouseDelta() == Vec2{});
    CHECK(scene.input().mouseWheel() == 0.0f);
    scene.platform.push(GamepadAxisEvent{1, GamepadAxis::RightTrigger, 1.0f});
    scene.key(Key::Space, true);
    CHECK_FALSE(*scene.input().isDown("jump"));

    scene.platform.push(WindowFocusEvent{true});
    scene.frame();
    CHECK_FALSE(*scene.input().isDown("jump"));
    scene.platform.push(GamepadButtonEvent{1, GamepadButton::South, false});
    scene.platform.push(GamepadButtonEvent{1, GamepadButton::South, true});
    scene.frame();
    CHECK(*scene.input().wasPressed("jump"));
}

TEST_CASE("the last used device is known, and a stick at rest does not count") {
    Scene scene;
    CHECK(*scene.input().lastDevice() == "keyboard");
    scene.platform.push(GamepadAxisEvent{1, GamepadAxis::LeftStickX, 0.1f});
    scene.frame();
    CHECK(*scene.input().lastDevice() == "keyboard");
    scene.platform.push(GamepadAxisEvent{1, GamepadAxis::LeftStickX, 0.5f});
    scene.frame();
    CHECK(*scene.input().lastDevice() == "gamepad");
    scene.platform.push(MouseMoveEvent{{1, 1}, {1, 1}});
    scene.frame();
    CHECK(*scene.input().lastDevice() == "mouse");
}

TEST_CASE("scripts are told when a gamepad is connected or removed") {
    Scene scene;
    std::vector<std::string> seen;
    corgi::Component& listener = *scene.world->find(scene.owner());
    scene.world->events().subscribe<GamepadConnected>(
        listener, [&](const GamepadConnected& event) { seen.push_back("+" + event.name); });
    scene.world->events().subscribe<GamepadDisconnected>(
        listener, [&](const GamepadDisconnected& event) { seen.push_back("-" + event.name); });
    scene.platform.push(GamepadConnectedEvent{4, "Pad"});
    scene.frame();
    CHECK(seen == std::vector<std::string>{"+Pad"});
    scene.platform.push(GamepadDisconnectedEvent{4});
    scene.frame();
    CHECK(seen == std::vector<std::string>{"+Pad", "-Pad"});
}

// --- Players -------------------------------------------------------------------------------------------------------

namespace {

using Names = std::vector<std::string>;

// Two gamepads, which are connected but belong to nobody.
struct Couch : Scene {
    Couch() {
        connect(11, "Red");
        connect(12, "Blue");
    }
    void connect(GamepadId id, const char* name) {
        platform.push(GamepadConnectedEvent{id, name});
        frame();
    }
    void disconnect(GamepadId id) {
        platform.push(GamepadDisconnectedEvent{id});
        frame();
    }
    void button(GamepadId id, bool down, GamepadButton which = GamepadButton::South) {
        platform.push(GamepadButtonEvent{id, which, down});
        frame();
    }
    void assign(const char* device, InputService::Player player) { REQUIRE(input().assignDevice(device, player).ok()); }
};

}  // namespace

TEST_CASE("each player controls only their own actions, and all devices still count together") {
    Couch scene;
    scene.assign("gamepad1", 1);
    scene.assign("gamepad2", 2);

    scene.stick(GamepadAxis::LeftStickX, 1.0f, GamepadAxis::LeftStickY, 0.0f, 12);
    scene.button(11, true);

    CHECK(*scene.input().wasPressed("jump", 1));
    CHECK_FALSE(*scene.input().wasPressed("jump", 2));
    CHECK(*scene.input().wasPressed("jump"));
    CHECK(*scene.input().axis("move", 1) == 0.0f);
    CHECK(*scene.input().axis("move", 2) == 1.0f);
    CHECK(scene.input().vector("aim", 2)->x == 1.0f);
    CHECK(*scene.input().axis("move") == 1.0f);
    // While one holds the button, the press of the other is one of its own.
    scene.button(12, true);
    CHECK(*scene.input().wasPressed("jump", 2));
    CHECK_FALSE(*scene.input().wasPressed("jump"));
    scene.button(11, false);
    CHECK(*scene.input().wasReleased("jump", 1));
    CHECK(*scene.input().isDown("jump", 2));
}

TEST_CASE("a player can use the keyboard with the mouse, and several devices") {
    Couch scene;
    scene.assign("keyboard", 1);
    scene.assign("gamepad1", 1);
    scene.assign("gamepad2", 2);

    scene.key(Key::D, true);
    CHECK(*scene.input().axis("move", 1) == 1.0f);
    CHECK(*scene.input().axis("move", 2) == 0.0f);
    CHECK(*scene.input().lastDevice(1) == "keyboard");
    scene.platform.push(MouseButtonEvent{MouseButton::Left, true});
    scene.button(12, true, GamepadButton::North);
    CHECK(*scene.input().isDown("jump", 1));
    CHECK_FALSE(*scene.input().isDown("jump", 2));
    CHECK(*scene.input().lastDevice(1) == "mouse");
    CHECK(*scene.input().lastDevice(2) == "gamepad");
    CHECK(*scene.input().devicesOf(1) == Names{"keyboard", "gamepad1"});
}

TEST_CASE("players join with the device that they press a button on") {
    Couch scene;
    CHECK(scene.input().pressedBy("jump")->empty());
    scene.button(12, true);
    CHECK(*scene.input().pressedBy("jump") == Names{"gamepad2"});
    CHECK_FALSE(*scene.input().playerOf("gamepad2"));
    scene.assign("gamepad2", 1);
    CHECK(*scene.input().playerOf("gamepad2") == 1);

    // The button that they joined with does nothing else until it is pressed again.
    scene.frame();
    CHECK(scene.input().pressedBy("jump")->empty());
    CHECK_FALSE(*scene.input().isDown("jump", 1));
    scene.button(12, false);
    scene.button(12, true);
    CHECK(*scene.input().wasPressed("jump", 1));

    // The next one can press while the first still holds the button.
    scene.platform.push(GamepadButtonEvent{11, GamepadButton::South, true});
    scene.platform.push(KeyEvent{Key::Space, true});
    scene.platform.push(KeyEvent{Key::Space, true, true});
    scene.frame();
    CHECK(*scene.input().pressedBy("jump") == Names{"gamepad1", "keyboard"});
}

TEST_CASE("the devices of a press are known in the frame of the press, also for a stick") {
    Scene scene(R"({"deadZone": 0.2, "actions": {
        "right": {"type": "button", "bindings": ["pad:LeftStickRight"]},
        "up": {"type": "button", "bindings": ["pad:LeftStickUp"]}}})");
    scene.platform.push(GamepadConnectedEvent{11, "Red"});
    scene.frame();
    int presses = 0;
    // The dead zone makes 0.55 less than what is needed. In the end, moving up also pushes the stick further right.
    for (const Vec2 raw : {Vec2{0.55f, 0}, {0.58f, 0}, {0.7f, 0}, {0.9f, 0}, {0.2f, 0}, {0.52f, 0}, {0.52f, 0.9f}}) {
        scene.stick(GamepadAxis::LeftStickX, raw.x, GamepadAxis::LeftStickY, raw.y, 11);
        scene.frame();
        INFO(raw.x << ", " << raw.y);
        for (const char* action : {"right", "up"}) {
            const bool pressed = *scene.input().wasPressed(action);
            CHECK(*scene.input().pressedBy(action) == (pressed ? Names{"gamepad1"} : Names{}));
            presses += pressed ? 1 : 0;
        }
    }
    CHECK(presses == 3);
}

TEST_CASE("a device that is taken from a player releases what is held on it") {
    Couch scene;
    scene.assign("gamepad1", 1);
    scene.button(11, true);
    scene.assign("gamepad1", std::nullopt);
    scene.frame();
    CHECK(*scene.input().wasReleased("jump", 1));
    CHECK_FALSE(*scene.input().isDown("jump", 1));
    CHECK(*scene.input().isDown("jump"));
    CHECK(scene.input().devicesOf(1)->empty());
}

TEST_CASE("a player who loses a gamepad keeps their place and gets the next one") {
    Couch scene;
    scene.assign("gamepad1", 1);
    scene.assign("gamepad2", 2);
    std::vector<std::string> seen;
    corgi::Component& listener = *scene.world->find(scene.owner());
    const auto note = [&](const char* sign, const auto& event) {
        seen.push_back(sign + event.device + " " + std::to_string(event.player.value_or(0)));
    };
    scene.world->events().subscribe<GamepadConnected>(listener, [&](const GamepadConnected& e) { note("+", e); });
    scene.world->events().subscribe<GamepadDisconnected>(listener, [&](const GamepadDisconnected& e) { note("-", e); });
    scene.button(12, true);

    scene.disconnect(12);
    CHECK(*scene.input().wasReleased("jump", 2));
    CHECK(scene.input().devicesOf(2)->empty());
    CHECK(*scene.input().playerOf("gamepad2") == 2);

    scene.connect(13, "Green");
    scene.button(13, true);
    CHECK(*scene.input().wasPressed("jump", 2));
    // Everyone has a gamepad, so this one is new.
    scene.connect(14, "Yellow");
    CHECK(seen == Names{"-gamepad2 2", "+gamepad2 2", "+gamepad3 0"});
}

TEST_CASE("two players who lose their gamepads get back their own") {
    Couch scene;
    scene.assign("gamepad1", 1);
    scene.assign("gamepad2", 2);
    scene.disconnect(11);
    scene.disconnect(12);
    scene.connect(21, "Blue");
    scene.connect(22, "Red");
    scene.button(21, true);
    CHECK(*scene.input().isDown("jump", 2));
    CHECK_FALSE(*scene.input().isDown("jump", 1));
}

TEST_CASE("one press of a player is seen exactly once in fixed updates") {
    Couch scene;
    scene.assign("gamepad2", 2);
    int seen = 0;
    scene.world->addSystem<Probe>(Phase::FixedUpdate, [&] { seen += *scene.input().wasPressed("jump", 2) ? 1 : 0; });
    scene.platform.push(GamepadButtonEvent{12, GamepadButton::South, true});
    scene.frame(1.0 / 144.0);
    for (int i = 0; i < 10; ++i) {
        scene.frame(1.0 / 30.0);
    }
    CHECK(seen == 1);
}

TEST_CASE("players and devices that do not exist are errors") {
    Couch scene;
    CHECK_FALSE(scene.input().isDown("jump", 0).ok());
    CHECK_FALSE(scene.input().isDown("jump", 9).ok());
    CHECK_FALSE(scene.input().devicesOf(9).ok());
    CHECK_FALSE(scene.input().assignDevice("gamepad1", 9).ok());
    CHECK_FALSE(scene.input().assignDevice("gamepad3", 1).ok());
    CHECK_FALSE(scene.input().assignDevice("mouse", 1).ok());
    CHECK_FALSE(scene.input().playerOf("").ok());
}

// --- The wheel -----------------------------------------------------------------------------------------------------

TEST_CASE("each step of the wheel presses an action once") {
    Scene scene(R"({"actions": {
        "next": {"type": "button", "bindings": ["mouse:WheelDown"]},
        "previous": {"type": "button", "bindings": ["mouse:WheelUp"]}}})");
    const auto turn = [&](float amount) {
        scene.platform.push(MouseWheelEvent{{0.0f, amount}});
        scene.frame();
    };
    turn(1.0f);
    CHECK(*scene.input().wasPressed("previous"));
    CHECK(*scene.input().wasReleased("previous"));
    CHECK_FALSE(*scene.input().isDown("previous"));
    CHECK_FALSE(*scene.input().wasPressed("next"));
    CHECK(*scene.input().pressedBy("previous") == Names{"keyboard"});
    scene.frame();
    CHECK_FALSE(*scene.input().wasPressed("previous"));
    // Some wheels report parts of a step.
    turn(-0.5f);
    CHECK_FALSE(*scene.input().wasPressed("next"));
    turn(-0.5f);
    CHECK(*scene.input().wasPressed("next"));
}

TEST_CASE("the wheel can be chosen as a binding") {
    Scene scene;
    CHECK(*scene.input().displayName("mouse:WheelUp") == "Mouse wheel up");
    REQUIRE(scene.input().rebind("jump", 1, "mouse:WheelUp", std::nullopt).ok());
    scene.platform.push(MouseWheelEvent{{0.0f, 1.0f}});
    scene.frame();
    CHECK(*scene.input().wasPressed("jump"));
}
