#pragma once

#include <bitset>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "mutt/basenji/result.h"
#include "mutt/collie/value.h"
#include "mutt/newfoundland/keys.h"

// The "input" section of the project file. See docs/specs/vizsla.md §2 and §4.3.

namespace mutt::vizsla {

enum class Stick { Left, Right };

// A stick used like a button.
struct StickDirection {
    enum class Side { Up, Down, Left, Right };
    Stick stick = Stick::Left;
    Side side = Side::Up;
    friend bool operator==(StickDirection, StickDirection) = default;
};

// One physical input, such as "key:Space" or "pad:LeftStick".
using Source = std::variant<newfoundland::Key, newfoundland::MouseButton, newfoundland::GamepadButton,
                            newfoundland::GamepadAxis, Stick, StickDirection>;
Result<Source> parseSource(std::string_view name);
// The name that parseSource accepts.
std::string sourceName(const Source& source);
// Whether using one also uses the other, such as a stick and one of its directions.
bool overlap(const Source& a, const Source& b);

// Everything on the devices that can be held, on any gamepad. Both axes of a stick count as held together.
inline constexpr std::size_t inputCount =
    static_cast<std::size_t>(newfoundland::Key::Count) + static_cast<std::size_t>(newfoundland::MouseButton::Count) +
    static_cast<std::size_t>(newfoundland::GamepadButton::Count) +
    static_cast<std::size_t>(newfoundland::GamepadAxis::Count);
using InputSet = std::bitset<inputCount>;
InputSet inputsOf(const Source& source);
InputSet allMouseButtons();
InputSet allKeys();

struct Binding {
    Source positive;
    // For an axis made of two inputs.
    std::optional<Source> negative;
    friend bool operator==(const Binding&, const Binding&) = default;
};

enum class ActionType { Button, Axis, Vector };

struct Action {
    std::string name;
    ActionType type = ActionType::Button;
    std::vector<Binding> bindings;
};

// What the contexts below receive.
enum class Blocks { Nothing, Bound, All };

// A set of actions that is active at the same time.
struct InputContext {
    std::string name;
    Blocks blocks = Blocks::Bound;
    std::vector<Action> actions;
};

inline constexpr std::string_view defaultContext = "default";
// Built in, for menus. Papillon decides when it is active.
inline constexpr std::string_view uiContext = "ui";

struct InputSettings {
    float deadZone = 0.15f;
    // The first is the default context, and the second is that of the UI.
    std::vector<InputContext> contexts;
};

// Errors name the action.
Result<InputSettings> readInputSettings(const collie::Value& section);

// Whether the parts of a binding suit an action of this type.
Result<void> checkBinding(const Binding& binding, ActionType type);
// As in the project file.
Result<Binding> readBinding(const collie::Value& value, ActionType type);
collie::Value writeBinding(const Binding& binding);

}  // namespace mutt::vizsla
