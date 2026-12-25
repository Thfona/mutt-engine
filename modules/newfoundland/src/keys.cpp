#include "mutt/newfoundland/keys.h"

#include <array>
#include <cstddef>

namespace mutt::newfoundland {
namespace {

constexpr std::array<std::string_view, static_cast<std::size_t>(Key::Count)> keyNames = {
    "Unknown", "A", "B", "C", "D", "E", "F", "G", "H", "I", "J", "K", "L", "M", "N", "O", "P", "Q", "R", "S", "T",
    "U", "V", "W", "X", "Y", "Z", "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "F1", "F2", "F3", "F4", "F5",
    "F6", "F7", "F8", "F9", "F10", "F11", "F12", "Space", "Enter", "Escape", "Tab", "Backspace", "Delete", "Left",
    "Right", "Up", "Down", "Home", "End", "LeftShift", "RightShift", "LeftCtrl", "RightCtrl", "LeftAlt", "RightAlt", "Comma",
    "Period", "Slash", "Semicolon", "Apostrophe", "LeftBracket", "RightBracket", "Backslash", "Minus", "Equals",
    "Grave", "Insert", "PageUp", "PageDown", "CapsLock", "NumLock", "ScrollLock", "PrintScreen", "Pause", "Menu",
    "IntlBackslash", "IntlRo", "Numpad0", "Numpad1", "Numpad2", "Numpad3", "Numpad4", "Numpad5", "Numpad6",
    "Numpad7", "Numpad8", "Numpad9", "NumpadPeriod", "NumpadComma", "NumpadDivide", "NumpadMultiply", "NumpadMinus",
    "NumpadPlus", "NumpadEquals", "NumpadEnter"};
static_assert(keyNames.back() == "NumpadEnter");

constexpr std::array<std::string_view, static_cast<std::size_t>(MouseButton::Count)> mouseNames = {"Left", "Middle", "Right",
                                                                                                  "Back", "Forward",
                                                                                                  "WheelUp", "WheelDown"};
static_assert(mouseNames.back() == "WheelDown");

constexpr std::array<std::string_view, static_cast<std::size_t>(GamepadButton::Count)> buttonNames = {
    "South", "East", "West", "North", "Start", "Back", "LeftShoulder", "RightShoulder", "LeftStickPress",
    "RightStickPress", "DPadUp", "DPadDown", "DPadLeft", "DPadRight"};
static_assert(buttonNames.back() == "DPadRight");

constexpr std::array<std::string_view, static_cast<std::size_t>(GamepadAxis::Count)> axisNames = {
    "LeftStickX", "LeftStickY", "RightStickX", "RightStickY", "LeftTrigger", "RightTrigger"};
static_assert(axisNames.back() == "RightTrigger");

template <class Enum, std::size_t Size>
std::string_view nameOf(const std::array<std::string_view, Size>& names, Enum value) {
    const auto index = static_cast<std::size_t>(value);
    return index < Size ? names[index] : std::string_view("Unknown");
}

template <class Enum, std::size_t Size>
std::optional<Enum> find(const std::array<std::string_view, Size>& names, std::string_view name, std::size_t first) {
    for (std::size_t i = first; i < Size; ++i) {
        if (names[i] == name) {
            return static_cast<Enum>(i);
        }
    }
    return std::nullopt;
}

}  // namespace

std::string_view keyName(Key key) { return nameOf(keyNames, key); }
std::string_view mouseButtonName(MouseButton button) { return nameOf(mouseNames, button); }
std::string_view gamepadButtonName(GamepadButton button) { return nameOf(buttonNames, button); }
std::string_view gamepadAxisName(GamepadAxis axis) { return nameOf(axisNames, axis); }

std::optional<Key> findKey(std::string_view name) { return find<Key>(keyNames, name, 1); }
std::optional<MouseButton> findMouseButton(std::string_view name) { return find<MouseButton>(mouseNames, name, 0); }
std::optional<GamepadButton> findGamepadButton(std::string_view name) {
    return find<GamepadButton>(buttonNames, name, 0);
}
std::optional<GamepadAxis> findGamepadAxis(std::string_view name) { return find<GamepadAxis>(axisNames, name, 0); }

}  // namespace mutt::newfoundland
