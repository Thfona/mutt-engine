#include <catch2/catch_test_macros.hpp>

#include "mutt/newfoundland/platform.h"

using namespace mutt;
using namespace mutt::newfoundland;

TEST_CASE("injected events arrive in order, once") {
    auto platform = createNullPlatform();
    platform->push(KeyEvent{Key::Space, true});
    platform->push(MouseMoveEvent{{10, 20}, {1, 2}});
    CHECK(platform->events().empty());

    const auto events = platform->pumpEvents();
    REQUIRE(events.size() == 2);
    CHECK(std::get<KeyEvent>(events[0]).key == Key::Space);
    CHECK(std::get<MouseMoveEvent>(events[1]).position == Vec2{10, 20});
    CHECK(platform->events().size() == 2);
    CHECK(platform->pumpEvents().empty());
}

TEST_CASE("the null platform has a clock and windows without a display") {
    auto platform = createNullPlatform();
    platform->advance(1'000);
    CHECK(platform->ticksNs() == 1'000);

    const WindowId window = platform->createWindow({.width = 320, .height = 200}).value();
    CHECK(platform->windowSize(window) == PixelSize{320, 200});
    platform->push(WindowResizedEvent{window, {640, 400}});
    platform->pumpEvents();
    CHECK(platform->windowSize(window) == PixelSize{640, 400});
}

TEST_CASE("every input name can be looked up again") {
    for (int i = 1; i < static_cast<int>(Key::Count); ++i) {
        const Key key = static_cast<Key>(i);
        CHECK(findKey(keyName(key)) == key);
    }
    for (int i = 0; i < static_cast<int>(GamepadButton::Count); ++i) {
        const auto button = static_cast<GamepadButton>(i);
        CHECK(findGamepadButton(gamepadButtonName(button)) == button);
    }
    CHECK(findKey("0") == Key::Digit0);
    CHECK(findGamepadAxis("LeftTrigger") == GamepadAxis::LeftTrigger);
    CHECK_FALSE(findKey("Unknown"));
    CHECK_FALSE(findMouseButton("Side"));
}
