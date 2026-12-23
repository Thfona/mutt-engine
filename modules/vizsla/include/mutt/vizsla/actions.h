#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "mutt/basenji/result.h"
#include "mutt/collie/value.h"
#include "mutt/newfoundland/keys.h"

// The "input" section of the project file. See docs/specs/vizsla.md §2.

namespace mutt::vizsla {

enum class Stick { Left, Right };

// One physical input, such as "key:Space" or "pad:LeftStick".
using Source = std::variant<newfoundland::Key, newfoundland::MouseButton, newfoundland::GamepadButton,
                            newfoundland::GamepadAxis, Stick>;
Result<Source> parseSource(std::string_view name);

struct Binding {
    Source positive;
    // For an axis made of two inputs.
    std::optional<Source> negative;
};

enum class ActionType { Button, Axis, Vector };

struct Action {
    std::string name;
    ActionType type = ActionType::Button;
    std::vector<Binding> bindings;
};

struct InputSettings {
    float deadZone = 0.15f;
    std::vector<Action> actions;
};

// Errors name the action.
Result<InputSettings> readInputSettings(const collie::Value& section);

}  // namespace mutt::vizsla
