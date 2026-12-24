#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <variant>

#include "headless_editor.h"
#include "mutt/shepherd/game_platform.h"
#include "mutt/shepherd/play_session.h"
#include "mutt/vizsla/input_service.h"

using namespace mutt;
using namespace mutt::shepherd;
using namespace mutt::shepherd::test;
using namespace mutt::newfoundland;

namespace {

constexpr double frame = 1.0 / 60.0;

// What the game got, in the order in which it got it.
std::vector<KeyEvent> keysOf(std::span<const PlatformEvent> events) {
    std::vector<KeyEvent> keys;
    for (const PlatformEvent& event : events) {
        if (const auto* key = std::get_if<KeyEvent>(&event)) {
            keys.push_back(*key);
        }
    }
    return keys;
}

struct Routed {
    std::unique_ptr<NullPlatform> real = createNullPlatform();
    GamePlatform game{*real};

    std::span<const PlatformEvent> frame(const std::vector<PlatformEvent>& events,
                                         const GamePlatform::Focus& focus = {.focused = true, .hovered = true}) {
        route(events, focus);
        return game.pumpEvents();
    }
    void route(const std::vector<PlatformEvent>& events, const GamePlatform::Focus& focus) {
        for (const PlatformEvent& event : events) {
            real->push(event);
        }
        real->pumpEvents();
        game.route(focus);
    }
};

}  // namespace

// --- Input of the running game ---

TEST_CASE("the game gets no input while its view has no focus") {
    Routed f;
    CHECK(f.frame({KeyEvent{Key::A, true}, MouseButtonEvent{MouseButton::Left, true}}, {}).empty());
    CHECK(f.frame({KeyEvent{Key::A, false}, MouseButtonEvent{MouseButton::Left, false}}, {}).empty());
    CHECK(f.frame({}).empty());
}

TEST_CASE("a key that is held when the focus goes is released, and pressed again when it returns") {
    Routed f;
    REQUIRE(keysOf(f.frame({KeyEvent{Key::A, true}})).size() == 1);

    auto keys = keysOf(f.frame({}, {}));
    REQUIRE(keys.size() == 1);
    CHECK_FALSE(keys[0].down);
    CHECK(f.frame({}, {}).empty());

    keys = keysOf(f.frame({}));
    REQUIRE(keys.size() == 1);
    CHECK(keys[0].down);
}

TEST_CASE("a press and release in one frame both reach the game") {
    Routed f;
    const auto keys = keysOf(f.frame({KeyEvent{Key::Space, true}, KeyEvent{Key::Space, false}}));
    REQUIRE(keys.size() == 2);
    CHECK(keys[0].down);
    CHECK_FALSE(keys[1].down);
}

TEST_CASE("what is held when a paused game takes a step reaches it") {
    Routed f;
    f.frame({});
    const GamePlatform::Focus paused{.focused = true, .hovered = true, .running = false};
    f.route({KeyEvent{Key::A, true}, KeyEvent{Key::B, true}}, paused);
    f.route({KeyEvent{Key::B, false}, MouseWheelEvent{{0, 1}}}, paused);

    const auto events = f.game.pumpEvents();

    REQUIRE(events.size() == 1);
    CHECK(keysOf(events).at(0).key == Key::A);
}

TEST_CASE("the keys of the play buttons and events about the window stay in the editor") {
    Routed f;
    CHECK(f.frame({KeyEvent{Key::F5, true}, KeyEvent{Key::F6, true}, KeyEvent{Key::F7, true}, QuitEvent{},
                   WindowResizedEvent{WindowId::None, {10, 10}}, FolderChosenEvent{}})
              .empty());
}

TEST_CASE("typed text reaches the game, and the system knows where it appears in the window") {
    Routed f;
    f.game.setArea({.shown = {100, 50, 640, 360}, .size = {1280, 720}});
    CHECK(f.frame({TextCompositionEvent{"a", 1, 0}, TextInputEvent{"b"}}).size() == 2);

    f.game.showTextInput({200, 100, 300, 40}, 60);
    REQUIRE(f.real->textInput());
    CHECK(f.real->textInput()->line == Rect{200, 100, 150, 20});
    CHECK(f.real->textInput()->caret == 30);

    CHECK(f.frame({TextInputEvent{"c"}}, {}).empty());
    f.game.showTextInput({200, 100, 300, 40}, 60);
    CHECK_FALSE(f.real->textInput());
}

TEST_CASE("the pointer is converted to the pixels of the game, and clicks elsewhere do not reach it") {
    Routed f;
    f.game.setArea({.shown = {100, 50, 640, 360}, .size = {1280, 720}});
    CHECK(f.game.windowSize(WindowId::None) == PixelSize{1280, 720});

    auto events = f.frame({MouseMoveEvent{{420, 230}, {10, 5}}, MouseButtonEvent{MouseButton::Left, true}});
    REQUIRE(events.size() == 2);
    const auto move = std::get<MouseMoveEvent>(events[0]);
    CHECK(move.position == Vec2{640, 360});
    CHECK(move.delta == Vec2{20, 10});
    CHECK(f.frame({MouseButtonEvent{MouseButton::Left, false}}).size() == 1);

    CHECK(f.frame({MouseButtonEvent{MouseButton::Left, true}}, {.focused = true, .hovered = false}).empty());
}

TEST_CASE("a gamepad is centred when the focus goes") {
    Routed f;
    f.frame({GamepadAxisEvent{3, GamepadAxis::LeftStickX, 0.5f}, GamepadButtonEvent{3, GamepadButton::South, true}});
    const auto lost = f.frame({}, {});
    REQUIRE(lost.size() == 2);
    CHECK_FALSE(std::get<GamepadButtonEvent>(lost[0]).down);
    CHECK(std::get<GamepadAxisEvent>(lost[1]).value == 0.0f);
    CHECK(f.frame({}).size() == 2);
}

TEST_CASE("a game learns which gamepads are connected when it starts, and does not lose them with the focus") {
    Routed f;
    f.route({GamepadConnectedEvent{3, "Pad"}}, {.running = false});

    const auto first = f.frame({});
    REQUIRE(first.size() == 1);
    CHECK(std::get<GamepadConnectedEvent>(first[0]).name == "Pad");
    CHECK(f.frame({}, {}).empty());
    CHECK(f.frame({}).empty());

    const auto unplugged = f.frame({GamepadDisconnectedEvent{3}}, {});
    REQUIRE(unplugged.size() == 1);
    CHECK(std::get<GamepadDisconnectedEvent>(unplugged[0]).gamepad == 3);
}

TEST_CASE("the game notices that the window loses the focus, but not that another panel has it") {
    Routed f;
    CHECK(f.frame({}, {}).empty());
    const auto lost = f.frame({WindowFocusEvent{false}}, {});
    REQUIRE(lost.size() == 1);
    CHECK_FALSE(std::get<WindowFocusEvent>(lost[0]).focused);
    const auto gained = f.frame({WindowFocusEvent{true}});
    REQUIRE(gained.size() == 1);
    CHECK(std::get<WindowFocusEvent>(gained[0]).focused);
}

TEST_CASE("a fixed size or shape is shown as large as the panel allows") {
    using Kind = GameSize::Kind;
    const GameArea panel = fitGame({"", Kind::Panel, {}}, {800, 600});
    CHECK(panel == GameArea{{0, 0, 800, 600}, {800, 600}});

    const GameArea resolution = fitGame({"", Kind::Resolution, {1920, 1080}}, {960, 1000});
    CHECK(resolution == GameArea{{0, 230, 960, 540}, {1920, 1080}});

    const GameArea shape = fitGame({"", Kind::Shape, {1, 1}}, {1000, 500});
    CHECK(shape == GameArea{{250, 0, 500, 500}, {500, 500}});

    // A panel without room must not make an empty texture.
    CHECK(fitGame({"", Kind::Shape, {21, 9}}, {0, 0}).size == PixelSize{1, 1});
}

// --- The running game ---

namespace {

terrier::HeadlessOptions game() {
    terrier::HeadlessOptions options;
    options.files = {{"mover.lua", R"(
local Mover = { properties = { { "speed", 3 } } }
function Mover:OnUpdate(dt)
    self.transform.position = self.transform.position + Vec2(self.speed * dt, 0)
    if self.transform.position.x > 100 then Game.quit() end
end
return Mover
)"},
                     {"broken.lua", "return +"}};
    return options;
}

Id64 createWithScript(HeadlessEditor& editor, const std::string& name, const char* path) {
    CommandScope edit(editor.document, "Create");
    auto object = edit.createObject(name);
    object.set(object.addComponent("Script"), "script", editor.asset(path, "Script"));
    REQUIRE(edit.commit().ok());
    return object.id();
}

std::unique_ptr<PlaySession> play(HeadlessEditor& editor) {
    auto session = PlaySession::playScene(editor.engine.engine(), editor.document);
    REQUIRE(session.ok());
    return std::move(session).value();
}

}  // namespace

TEST_CASE("playing does not change the open scene") {
    HeadlessEditor editor(game());
    const Id64 hero = createWithScript(editor, "Hero", "res://mover.lua");
    const std::string before = editor.text();
    {
        const auto session = play(editor);
        for (int i = 0; i < 100; ++i) {
            REQUIRE(session->update(frame));
        }
        REQUIRE(session->find(hero));
        CHECK(session->find(hero)->transform().position().x == Catch::Approx(5.0f).epsilon(0.01));
        CHECK(editor.document.find(hero)->transform().position().x == 0.0f);
    }
    CHECK(editor.text() == before);
    CHECK_FALSE(editor.document.history().nextRedo());
}

TEST_CASE("values can be tried out in the running game and are not commands") {
    HeadlessEditor editor(game());
    const Id64 hero = createWithScript(editor, "Hero", "res://mover.lua");
    const std::string before = editor.text();
    const auto session = play(editor);
    session->update(frame);
    const std::string lastCommand = editor.document.history().nextUndo()->name;

    CommandScope edit(static_cast<SceneObjects&>(*session), "Try");
    edit.object(hero).set("Script.properties.speed", 60.0).set("transform.position", Vec2{10, 0});
    REQUIRE(edit.commit().ok());
    session->update(frame);

    CHECK(session->find(hero)->transform().position().x == Catch::Approx(11.0f));
    CHECK(editor.document.history().nextUndo()->name == lastCommand);
    CHECK(editor.text() == before);
}

TEST_CASE("objects of the running game cannot be created or removed by the editor") {
    HeadlessEditor editor(game());
    const Id64 hero = createWithScript(editor, "Hero", "res://mover.lua");
    const auto session = play(editor);
    for (int i = 0; i < 3; ++i) {
        CommandScope edit(static_cast<SceneObjects&>(*session), "Try");
        if (i == 0) {
            edit.object(hero).destroy();
        } else if (i == 1) {
            edit.createObject("New");
        } else {
            edit.object(hero).addComponent("Camera");
        }
        CHECK(edit.commit().error().code() == ErrorCode::Unavailable);
    }
    CHECK(session->scene().roots().size() == 1);
}

TEST_CASE("a game that quits says so, and a script that does not load does not keep the game from starting") {
    HeadlessEditor editor(game());
    const Id64 hero = createWithScript(editor, "Hero", "res://mover.lua");
    createWithScript(editor, "Broken", "res://broken.lua");
    const auto session = play(editor);
    CHECK(session->update(frame));
    session->find(hero)->transform().setPosition({200, 0});
    CHECK_FALSE(session->update(frame));
}

TEST_CASE("a suspended game moves on by single steps") {
    HeadlessEditor editor(game());
    const Id64 hero = createWithScript(editor, "Hero", "res://mover.lua");
    const auto session = play(editor);
    session->setSuspended(true);
    const auto x = [&] { return session->find(hero)->transform().position().x; };
    session->update(1.0);
    CHECK(x() == 0.0f);
    session->step();
    session->update(1.0);
    session->update(1.0);
    CHECK(x() == Catch::Approx(3.0f / 60.0f));
}

TEST_CASE("the project is played from the file of its first scene, without unsaved changes") {
    terrier::HeadlessOptions options = game();
    options.files["project.mutt"] =
        R"({"format": "mutt.project", "version": 1, "name": "Game", "startScene": "res://first.scene"})";
    HeadlessEditor editor(std::move(options));
    editor.create("Saved");
    REQUIRE(editor.document.saveAs("res://first.scene").ok());
    REQUIRE(editor.engine.engine().assets().openIndex(labrador::IndexSource::Scan).ok());
    editor.create("Unsaved");

    const auto session = PlaySession::playProject(editor.engine.engine());

    REQUIRE(session.ok());
    CHECK((*session)->scene().find("Saved"));
    CHECK_FALSE((*session)->scene().find("Unsaved"));
}

TEST_CASE("a project without a first scene is not played") {
    HeadlessEditor editor;
    CHECK(PlaySession::playProject(editor.engine.engine()).error().code() == ErrorCode::NotFound);
}

TEST_CASE("playing the sample game leaves its scene as it was") {
    HeadlessEditor editor({.copyOf = MUTT_SAMPLES_FOLDER "/platformer"});
    REQUIRE(editor.document.open("res://scenes/level1.scene").ok());
    const std::string before = editor.text();
    GameObject& player = editor.find("Player");
    const Vec2 start = player.transform().position();
    {
        const auto session = play(editor);
        editor.engine.platform().push(KeyEvent{Key::D, true});
        for (int i = 0; i < 100; ++i) {
            REQUIRE(session->update(frame));
        }
        CHECK(session->find(player.fileId())->transform().position().x > start.x + 1.0f);
        CHECK(player.transform().position() == start);
    }
    CHECK(editor.text() == before);
    CHECK_FALSE(editor.document.isChanged());
    CHECK(editor.engine.log().errorCount() == 0);
}
