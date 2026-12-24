#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

// Names of physical inputs. These are the names used by bindings, see docs/specs/vizsla.md §2.

namespace mutt::newfoundland {

// Keys by physical position, named after the US layout.
enum class Key : std::uint8_t {
    Unknown,
    A, B, C, D, E, F, G, H, I, J, K, L, M, N, O, P, Q, R, S, T, U, V, W, X, Y, Z,
    Digit0, Digit1, Digit2, Digit3, Digit4, Digit5, Digit6, Digit7, Digit8, Digit9,
    F1, F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12,
    Space, Enter, Escape, Tab, Backspace, Delete,
    Left, Right, Up, Down, Home, End,
    LeftShift, RightShift, LeftCtrl, RightCtrl, LeftAlt, RightAlt,
    Comma, Period, Slash, Semicolon, Apostrophe, LeftBracket, RightBracket, Backslash, Minus, Equals, Grave,
    Count,
};

enum class MouseButton : std::uint8_t { Left, Middle, Right, Count };

// Buttons by position. South is A on Xbox controllers and Cross on PlayStation controllers.
enum class GamepadButton : std::uint8_t {
    South, East, West, North, Start, Back, LeftShoulder, RightShoulder, LeftStickPress, RightStickPress,
    DPadUp, DPadDown, DPadLeft, DPadRight,
    Count,
};

// Sticks range from -1 to 1 with up positive. Triggers range from 0 to 1.
enum class GamepadAxis : std::uint8_t {
    LeftStickX, LeftStickY, RightStickX, RightStickY, LeftTrigger, RightTrigger,
    Count,
};

std::string_view keyName(Key key);
std::string_view mouseButtonName(MouseButton button);
std::string_view gamepadButtonName(GamepadButton button);
std::string_view gamepadAxisName(GamepadAxis axis);

std::optional<Key> findKey(std::string_view name);
std::optional<MouseButton> findMouseButton(std::string_view name);
std::optional<GamepadButton> findGamepadButton(std::string_view name);
std::optional<GamepadAxis> findGamepadAxis(std::string_view name);

}  // namespace mutt::newfoundland
