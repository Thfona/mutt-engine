#include <SDL3/SDL.h>

#include <catch2/catch_test_macros.hpp>
#include <variant>
#include <vector>

#include "mutt/basenji/assert.h"
#include "mutt/newfoundland/platform.h"

using namespace mutt;
using namespace mutt::newfoundland;

// Uses the real SDL platform without a display, and gamepads that SDL simulates.

namespace {

SDL_JoystickID plugIn(Uint16 vendor = 0, Uint16 product = 0) {
    SDL_VirtualJoystickDesc desc;
    SDL_INIT_INTERFACE(&desc);
    desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
    desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    desc.vendor_id = vendor;
    desc.product_id = product;
    desc.name = "Test Gamepad";
    const SDL_JoystickID id = SDL_AttachVirtualJoystick(&desc);
    REQUIRE(id != 0);
    return id;
}

// The state of the south button in the events of this gamepad. Others may be connected to the computer.
std::vector<bool> presses(Platform& platform, SDL_JoystickID id) {
    std::vector<bool> result;
    for (const PlatformEvent& event : platform.pumpEvents()) {
        const auto* button = std::get_if<GamepadButtonEvent>(&event);
        if (button && button->gamepad == id && button->button == GamepadButton::South) {
            result.push_back(button->down);
        }
    }
    return result;
}

int disconnections(Platform& platform, SDL_JoystickID id) {
    int count = 0;
    for (const PlatformEvent& event : platform.pumpEvents()) {
        const auto* removed = std::get_if<GamepadDisconnectedEvent>(&event);
        count += removed && removed->gamepad == id;
    }
    return count;
}

void setSouth(SDL_JoystickID id, bool down) {
    SDL_Joystick* joystick = SDL_GetJoystickFromID(id);
    REQUIRE(joystick);  // the platform opened it
    REQUIRE(SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_SOUTH, down));
}

}  // namespace

TEST_CASE("a gamepad works when it is plugged in after the start, and again after it was unplugged") {
    basenji::setMainThread();
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    auto platform = createSdlPlatform();
    REQUIRE(platform.ok());
    (*platform)->pumpEvents();

    for (int i = 0; i < 2; ++i) {
        const SDL_JoystickID id = plugIn();
        (*platform)->pumpEvents();
        setSouth(id, true);
        CHECK(presses(**platform, id) == std::vector<bool>{true});
        REQUIRE(SDL_DetachVirtualJoystick(id));
        CHECK(disconnections(**platform, id) == 1);
    }
}

TEST_CASE("a gamepad is announced before its input, and its buttons have the labels of its kind") {
    basenji::setMainThread();
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    auto platform = createSdlPlatform();
    REQUIRE(platform.ok());
    (*platform)->pumpEvents();
    CHECK((*platform)->keyLabel(Key::W) == "W");

    const SDL_JoystickID id = plugIn();
    int announced = 0;
    for (const PlatformEvent& event : (*platform)->pumpEvents()) {
        const auto* connected = std::get_if<GamepadConnectedEvent>(&event);
        announced += connected && connected->gamepad == id && !connected->name.empty();
    }
    CHECK(announced == 1);
    const std::string label = (*platform)->buttonLabel(GamepadButton::South);
    CHECK((label.empty() || label == "A" || label == "B" || label == "Cross"));
    CHECK((*platform)->buttonLabel(GamepadButton::Start).empty());
    REQUIRE(SDL_DetachVirtualJoystick(id));
    (*platform)->pumpEvents();
    CHECK((*platform)->buttonLabel(GamepadButton::South).empty());
}

TEST_CASE("a gamepad that is present at the start works") {
    basenji::setMainThread();
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    REQUIRE(SDL_InitSubSystem(SDL_INIT_GAMEPAD));
    const SDL_JoystickID id = plugIn();
    auto platform = createSdlPlatform();
    REQUIRE(platform.ok());
    (*platform)->pumpEvents();
    setSouth(id, true);
    CHECK(presses(**platform, id) == std::vector<bool>{true});
}

TEST_CASE("buttons have the labels of the gamepad that is used") {
    basenji::setMainThread();
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    auto platform = createSdlPlatform();
    REQUIRE(platform.ok());
    (*platform)->pumpEvents();
    const SDL_JoystickID xbox = plugIn(0x045e, 0x02ea);
    const SDL_JoystickID playStation = plugIn(0x054c, 0x0ce6);
    (*platform)->pumpEvents();
    CHECK((*platform)->buttonLabel(GamepadButton::South) == "Cross");

    setSouth(xbox, true);
    (*platform)->pumpEvents();
    CHECK((*platform)->buttonLabel(GamepadButton::South) == "A");

    REQUIRE(SDL_DetachVirtualJoystick(xbox));
    (*platform)->pumpEvents();
    CHECK((*platform)->buttonLabel(GamepadButton::South) == "Cross");
    REQUIRE(SDL_DetachVirtualJoystick(playStation));
}
