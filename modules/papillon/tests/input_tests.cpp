#include "ui_fixture.h"

using namespace mutt;
using namespace mutt::papillon;
using namespace mutt::papillon::test;

using Events = std::vector<std::string>;

namespace {

constexpr Vec2 middle{640, 360};

// Three buttons below each other, and one to the right of the second.
struct Menu {
    Canvas& canvas;
    UIButton& top;
    UIButton& center;
    UIButton& bottom;
    UIButton& side;

    explicit Menu(Ui& ui, bool modal = true)
        : canvas(ui.canvas("Menu")),
          top(ui.button("Top", canvas, {0, 100})),
          center(ui.button("Center", canvas)),
          bottom(ui.button("Bottom", canvas, {0, -100})),
          side(ui.button("Side", canvas, {200, 0})) {
        canvas.setModal(modal);
        canvas.setFirstFocus(top.gameObject().handle());
    }
};

}  // namespace

// --- Pointer -----------------------------------------------------------------------------------------------------

TEST_CASE("a click needs a press and a release on the same button") {
    Ui ui;
    Canvas& canvas = ui.canvas();
    ui.button("Play", canvas);
    ui.button("Quit", canvas, {0, -100});
    ui.frame();
    ui.moveMouse(middle);
    CHECK(ui.takeEvents() == Events{"Play focused", "Play hovered"});

    SECTION("pressed and released") {
        ui.mouse(true);
        CHECK(ui.takeEvents().empty());
        ui.mouse(false);
        CHECK(ui.takeEvents() == Events{"Play clicked"});
    }
    SECTION("within one frame") {
        ui.platform.push(MouseButtonEvent{MouseButton::Left, true});
        ui.mouse(false);
        CHECK(ui.takeEvents() == Events{"Play clicked"});
    }
    SECTION("moved off before the release") {
        ui.mouse(true);
        ui.moveMouse({10, 10});
        ui.mouse(false);
        CHECK(ui.takeEvents().empty());
    }
    SECTION("released on another button") {
        ui.mouse(true);
        ui.moveMouse({640, 460});
        ui.mouse(false);
        CHECK(ui.takeEvents() == Events{"Quit focused", "Quit hovered"});
    }
    SECTION("the window lost the focus in between") {
        ui.mouse(true);
        ui.platform.push(WindowFocusEvent{.focused = false});
        ui.platform.push(WindowFocusEvent{.focused = true});
        ui.mouse(false);
        CHECK(ui.takeEvents().empty());
    }
}

TEST_CASE("a click reaches only the topmost element") {
    Ui ui;
    Canvas& back = ui.canvas("Back");
    ui.button("Below", back);
    Canvas& front = ui.canvas("Front");
    const bool isButton = GENERATE(true, false);
    if (isButton) {
        ui.button("Above", front);
    } else {
        ui.element("Panel", front).setBlocksPointer(true);
    }
    ui.frame();

    SECTION("in front") {
        ui.moveMouse(middle);
        ui.mouse(true);
        ui.mouse(false);
        CHECK(ui.takeEvents() == (isButton ? Events{"Above focused", "Above hovered", "Above clicked"} : Events{}));
    }
    SECTION("after the order of the canvases changed") {
        back.setOrder(1);
        ui.frame();
        ui.moveMouse(middle);
        ui.mouse(true);
        ui.mouse(false);
        CHECK(ui.takeEvents() == Events{"Below focused", "Below hovered", "Below clicked"});
    }
}

TEST_CASE("clicking a button does nothing in the game, and clicking beside it does") {
    Ui ui;
    Canvas& canvas = ui.canvas();
    UIButton& button = ui.button("Play", canvas);
    button.setInteractable(GENERATE(true, false));  // a disabled one does not let clicks through
    ui.element("Picture", canvas, {100, 100}, {300, 0}).gameObject().addComponent<UIImage>();
    ui.frame();

    ui.moveMouse(middle);
    ui.mouse(true);
    CHECK_FALSE(ui.isDown("fire"));
    ui.mouse(false);

    ui.moveMouse({940, 360});
    ui.mouse(true);
    CHECK(ui.isDown("fire"));
    ui.mouse(false);
}

TEST_CASE("a button that was turned is hit where it is drawn") {
    Ui ui;
    UIButton& button = ui.button("Play", ui.canvas(), {}, {200, 20});
    button.gameObject().transform().setRotation(90);
    ui.frame();

    ui.moveMouse({640, 440});
    CHECK(ui.focused() == "Play");
    ui.moveMouse({720, 360});
    CHECK(ui.focused().empty());
}

TEST_CASE("pointing at a button of a display in the game takes its keys only while it is there") {
    Ui ui;
    ui.button("Inventory", ui.canvas());
    ui.frame();
    ui.moveMouse(middle);
    ui.key(Key::Space, true);
    CHECK_FALSE(ui.isDown("jump"));
    ui.key(Key::Space, false);

    ui.moveMouse({10, 10});
    ui.frame();
    ui.key(Key::Space, true);

    CHECK(ui.focused().empty());
    CHECK(ui.isDown("jump"));
}

TEST_CASE("the focus stays in a menu when the pointer leaves it") {
    Ui ui;
    Menu menu(ui);
    ui.frame();
    ui.moveMouse(middle);
    REQUIRE(ui.focused() == "Center");

    ui.moveMouse({10, 10});

    CHECK(ui.focused() == "Center");
}

// --- Focus -------------------------------------------------------------------------------------------------------

TEST_CASE("the first element is in focus when a canvas appears") {
    Ui ui;
    Menu menu(ui);
    ui.frame(2);
    CHECK(ui.focused() == "Top");
    CHECK(ui.takeEvents() == Events{"Top focused"});
}

TEST_CASE("directions lead to the nearest button that way") {
    Ui ui;
    Menu menu(ui);
    ui.frame();
    const auto press = [&](Key key) {
        ui.tap(key);
        return ui.focused();
    };
    CHECK(press(Key::Down) == "Center");
    CHECK(press(Key::Right) == "Side");
    CHECK(press(Key::Right) == "Side");  // nothing is there
    CHECK(press(Key::Left) == "Center");
    CHECK(press(Key::Down) == "Bottom");
    CHECK(press(Key::Up) == "Center");
    CHECK(press(Key::Up) == "Top");
}

TEST_CASE("a button can name the next one, and disabled ones are skipped") {
    Ui ui;
    Menu menu(ui);
    menu.center.setInteractable(false);
    menu.bottom.setDown(menu.top.gameObject().handle());
    menu.bottom.setUp(menu.center.gameObject().handle());
    ui.frame();

    ui.tap(Key::Down);
    CHECK(ui.focused() == "Bottom");
    ui.tap(Key::Down);
    CHECK(ui.focused() == "Top");
    ui.tap(Key::Down);
    ui.tap(Key::Up);  // its own choice is disabled, so the nearest one that is left
    CHECK(ui.focused() != "Center");
    CHECK(ui.focused() != "Bottom");
}

TEST_CASE("holding a direction repeats after a while") {
    Ui ui;
    Canvas& canvas = ui.canvas();
    canvas.setModal(true);
    for (int i = 0; i < 8; ++i) {
        UIButton& button = ui.button(std::to_string(i), canvas, {0, 300.0f - 80.0f * static_cast<float>(i)});
        if (i == 0) {
            canvas.setFirstFocus(button.gameObject().handle());
        }
    }
    ui.frame();
    ui.key(Key::Down, true);
    CHECK(ui.focused() == "1");
    ui.frame(23);
    CHECK(ui.focused() == "1");
    ui.frame(2);  // 0.4 seconds
    CHECK(ui.focused() == "2");
    ui.frame(12);  // 0.2 seconds
    CHECK(ui.focused() == "4");
    ui.key(Key::Down, false);
    ui.frame(60);
    CHECK(ui.focused() == "4");
}

TEST_CASE("a gamepad reaches and presses every button of a menu") {
    Ui ui;
    Menu menu(ui);
    ui.frame();
    ui.takeEvents();
    Events clicked;
    for (const GamepadButton direction : {GamepadButton::DPadDown, GamepadButton::DPadRight, GamepadButton::DPadLeft,
                                          GamepadButton::DPadDown}) {
        ui.tap(direction);
        ui.tap(GamepadButton::South);
        for (std::string& event : ui.takeEvents()) {
            if (event.ends_with("clicked")) {
                clicked.push_back(std::move(event));
            }
        }
    }
    CHECK(clicked == Events{"Center clicked", "Side clicked", "Center clicked", "Bottom clicked"});
}

TEST_CASE("only one button is highlighted when a player changes from the pointer to the keys") {
    Ui ui;
    Menu menu(ui);
    ui.frame();
    ui.moveMouse(middle);
    ui.tap(Key::Up);
    CHECK(ui.focused() == "Top");
    ui.moveMouse({641, 360});
    CHECK(ui.focused() == "Center");
}

TEST_CASE("the nearest button is in focus when the current one goes away") {
    Ui ui;
    Menu menu(ui);
    ui.frame();
    ui.tap(Key::Down);
    ui.tap(Key::Down);
    REQUIRE(ui.focused() == "Bottom");

    SECTION("disabled") { menu.bottom.setInteractable(false); }
    SECTION("hidden") { menu.bottom.gameObject().setActive(false); }
    SECTION("destroyed") { menu.bottom.gameObject().destroy(); }
    ui.frame();

    CHECK(ui.focused() == "Center");
}

TEST_CASE("nothing is in focus when no button is left") {
    Ui ui;
    Canvas& canvas = ui.canvas();
    UIButton& button = ui.button("Only", canvas);
    ui.frame();
    REQUIRE(ui.service().focus(button.gameObject().handle()).ok());
    ui.frame();
    REQUIRE(ui.focused() == "Only");

    button.setInteractable(false);
    ui.frame();

    CHECK(ui.focused().empty());
}

TEST_CASE("the focus returns to a menu when the one above it closes") {
    Ui ui;
    Menu menu(ui);
    ui.frame();
    ui.tap(Key::Down);
    REQUIRE(ui.focused() == "Center");
    Canvas& options = ui.canvas("Options");
    options.setModal(true);
    options.setFirstFocus(ui.button("Back", options).gameObject().handle());
    ui.frame();
    CHECK(ui.focused() == "Back");

    options.gameObject().setActive(false);
    ui.frame();

    CHECK(ui.focused() == "Center");
}

TEST_CASE("the first element is in focus when a click replaces a menu with another one") {
    Ui ui;
    Canvas& menu = ui.canvas("Menu");
    ui.button("Play", menu);
    ui.frame();
    ui.moveMouse(middle);
    REQUIRE(ui.focused() == "Play");

    menu.gameObject().destroy();
    Canvas& options = ui.canvas("Options");
    options.setFirstFocus(ui.button("Back", options, {0, 100}).gameObject().handle());
    ui.frame();
    CHECK(ui.focused() == "Back");

    // The pointer did not choose it, so it does not lose it either.
    ui.moveMouse({10, 10});
    ui.frame();
    CHECK(ui.focused() == "Back");
}

TEST_CASE("only buttons in a canvas can be put in focus") {
    Ui ui;
    Canvas& canvas = ui.canvas();
    UIRect& panel = ui.element("Panel", canvas);
    GameObject& lonely = *ui.world->scene().createObject("Lonely");
    lonely.addComponent<UIButton>();
    CHECK_FALSE(ui.service().focus(panel.gameObject().handle()).ok());
    CHECK_FALSE(ui.service().focus(lonely.handle()).ok());
    CHECK_FALSE(ui.service().focus({}).ok());
}

TEST_CASE("a script chooses the focus of a menu that it has just made") {
    Ui ui;
    Menu menu(ui);
    REQUIRE(ui.service().focus(menu.bottom.gameObject().handle()).ok());
    ui.frame();
    CHECK(ui.focused() == "Bottom");
    ui.service().clearFocus();
    ui.frame();
    CHECK(ui.focused().empty());
    ui.tap(Key::Down);  // a menu always answers the keys
    CHECK(ui.focused() == "Top");
}

// --- Keeping input separate --------------------------------------------------------------------------------------

TEST_CASE("a modal canvas blocks the game and the canvases below") {
    Ui ui;
    Canvas& below = ui.canvas("Below");
    ui.button("Hidden", below);
    ui.canvas("Message").setModal(true);
    ui.frame();
    ui.moveMouse(middle);
    ui.mouse(true);
    ui.key(Key::F, true);

    CHECK_FALSE(ui.isDown("fire"));
    CHECK(ui.takeEvents().empty());
}

TEST_CASE("a display with focus blocks only the keys that it uses") {
    Ui ui;
    UIButton& button = ui.button("Slot", ui.canvas());
    ui.frame();
    REQUIRE(ui.service().focus(button.gameObject().handle()).ok());
    ui.key(Key::F, true);
    CHECK(ui.isDown("fire"));
    ui.key(Key::Space, true);
    CHECK_FALSE(ui.isDown("jump"));
}

TEST_CASE("the key that opens a menu does not close it, and the other way round") {
    Ui ui;
    Canvas& menu = ui.canvas("Pause");
    menu.setModal(true);
    menu.gameObject().setActive(false);
    ui.frame();

    ui.platform.push(KeyEvent{Key::Escape, true});
    ui.frame();
    REQUIRE(ui.wasPressed("pause"));
    menu.gameObject().setActive(true);
    ui.frame(3);
    ui.key(Key::Escape, false);
    CHECK(ui.takeEvents().empty());

    ui.key(Key::Escape, true);
    CHECK(ui.takeEvents() == Events{"Pause cancelled"});
    menu.gameObject().setActive(false);
    ui.frame(3);
    CHECK_FALSE(ui.wasPressed("pause"));
    CHECK_FALSE(ui.isDown("pause"));
    ui.key(Key::Escape, false);
    ui.key(Key::Escape, true);
    CHECK(ui.wasPressed("pause"));
}

TEST_CASE("during a pause, only a canvas that keeps running receives input") {
    Ui ui;
    ui.button("Inventory", ui.canvas("Display"));
    Canvas& menu = ui.canvas("Pause");
    ui.button("Resume", menu, {0, 200});
    menu.gameObject().setRunWhilePaused(true);
    ui.frame();
    ui.time.paused = true;
    ui.time.delta = 0;

    ui.moveMouse(middle);
    ui.mouse(true);
    ui.mouse(false);
    CHECK(ui.takeEvents().empty());

    ui.moveMouse({640, 160});
    ui.mouse(true);
    ui.mouse(false);
    CHECK(ui.takeEvents() == Events{"Resume focused", "Resume hovered", "Resume clicked"});
}

TEST_CASE("a button that a handler has hidden receives no more events") {
    Ui ui;
    Canvas& canvas = ui.canvas();
    UIButton& button = ui.button("Once", canvas);
    button.gameObject().getComponent<Listener>()->onClick = [&] { canvas.gameObject().setActive(false); };
    ui.frame();
    ui.moveMouse(middle);
    ui.takeEvents();

    for (const bool down : {true, false, true, false}) {
        ui.platform.push(MouseButtonEvent{MouseButton::Left, down});
    }
    ui.frame();

    CHECK(ui.takeEvents() == Events{"Once clicked"});
}

// --- One player ----------------------------------------------------------------------------------------------------

namespace {

void connect(Ui& ui, GamepadId id, const char* device, std::int64_t player) {
    ui.platform.push(GamepadConnectedEvent{id, "Pad"});
    ui.frame();
    REQUIRE(ui.controlsService().assignDevice(device, player).ok());
}

void press(Ui& ui, GamepadId id, GamepadButton button) {
    for (const bool down : {true, false}) {
        ui.platform.push(GamepadButtonEvent{id, button, down});
        ui.frame();
    }
}

}  // namespace

TEST_CASE("everyone can use a menu until it is limited to one player") {
    Ui ui;
    Menu menu(ui);
    connect(ui, 1, "gamepad1", 1);
    connect(ui, 2, "gamepad2", 2);
    press(ui, 2, GamepadButton::DPadDown);
    CHECK(ui.focused() == "Center");

    REQUIRE(ui.service().setPlayer(1).ok());
    press(ui, 2, GamepadButton::DPadDown);
    ui.key(Key::Down, true);
    ui.key(Key::Down, false);
    CHECK(ui.focused() == "Center");
    press(ui, 1, GamepadButton::DPadDown);
    CHECK(ui.focused() == "Bottom");

    REQUIRE(ui.service().setPlayer(std::nullopt).ok());
    press(ui, 2, GamepadButton::DPadUp);
    CHECK(ui.focused() == "Center");
    CHECK_FALSE(ui.service().setPlayer(9).ok());
}

TEST_CASE("the mouse works in the menu of a player only if it is theirs") {
    Ui ui;
    Menu menu(ui);
    connect(ui, 1, "gamepad1", 1);
    REQUIRE(ui.controlsService().assignDevice("keyboard", 2).ok());
    REQUIRE(ui.service().setPlayer(1).ok());
    ui.frame();
    ui.takeEvents();
    const auto click = [&] {
        ui.moveMouse(middle);
        ui.mouse(true);
        ui.mouse(false);
        ui.frame();
        const Events events = ui.takeEvents();
        return std::ranges::find(events, "Center clicked") != events.end();
    };
    CHECK_FALSE(click());
    REQUIRE(ui.service().setPlayer(2).ok());
    CHECK(click());
}

TEST_CASE("everyone can use the menu of a player who has lost their gamepad") {
    Ui ui;
    Menu menu(ui);
    connect(ui, 1, "gamepad1", 1);
    REQUIRE(ui.service().setPlayer(1).ok());
    ui.platform.push(GamepadDisconnectedEvent{1});
    ui.frame();
    ui.key(Key::Down, true);
    CHECK(ui.focused() == "Center");
}

TEST_CASE("a display that one player uses takes no buttons from the others") {
    Ui ui;
    UIButton& button = ui.button("Slot", ui.canvas());
    connect(ui, 1, "gamepad1", 1);
    REQUIRE(ui.controlsService().assignDevice("keyboard", 2).ok());
    REQUIRE(ui.service().setPlayer(1).ok());
    REQUIRE(ui.service().focus(button.gameObject().handle()).ok());
    ui.frame();
    ui.key(Key::Space, true);
    CHECK(*ui.controlsService().isDown("jump", 2));
}
