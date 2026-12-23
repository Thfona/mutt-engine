#include "mutt/vizsla/actions.h"

#include <algorithm>
#include <format>

namespace mutt::vizsla {
namespace {

Error invalid(std::string text) { return Error(ErrorCode::InvalidData, std::move(text)); }

Result<Source> readSource(const collie::Value& value) {
    const std::string* name = value.asString();
    if (!name) {
        return invalid(std::format("expected the name of an input, but got {}", value.typeName()));
    }
    return parseSource(*name);
}

bool isStickAxis(const Source& source) {
    const auto* axis = std::get_if<newfoundland::GamepadAxis>(&source);
    return axis && *axis != newfoundland::GamepadAxis::LeftTrigger && *axis != newfoundland::GamepadAxis::RightTrigger;
}

Result<Binding> readBinding(const collie::Value& value, ActionType type) {
    if (const collie::Object* object = value.asObject()) {
        const collie::Value* negative = object->find("negative");
        const collie::Value* positive = object->find("positive");
        if (type != ActionType::Axis || !negative || !positive || object->size() != 2) {
            return invalid("only an axis can have a binding with several parts, which are \"negative\" and \"positive\"");
        }
        MUTT_TRY_ASSIGN(const Source up, readSource(*positive));
        MUTT_TRY_ASSIGN(const Source down, readSource(*negative));
        for (const Source& part : {up, down}) {
            if (std::holds_alternative<Stick>(part) || isStickAxis(part)) {
                return invalid("\"negative\" and \"positive\" must be buttons or triggers");
            }
        }
        return Binding{up, down};
    }
    MUTT_TRY_ASSIGN(const Source source, readSource(value));
    const bool stick = std::holds_alternative<Stick>(source);
    if (type == ActionType::Vector && !stick) {
        return invalid(std::format("\"{}\" is not a stick, which a vector needs", *value.asString()));
    }
    if (type != ActionType::Vector && stick) {
        return invalid(std::format("\"{}\" can only be bound to a vector", *value.asString()));
    }
    if (type == ActionType::Button && isStickAxis(source)) {
        return invalid(std::format("\"{}\" can only be bound to an axis", *value.asString()));
    }
    return Binding{source, std::nullopt};
}

Result<Action> readAction(const std::string& name, const collie::Value& value) {
    Action action{name, ActionType::Button, {}};
    const collie::Object* object = value.asObject();
    const collie::Value* type = object ? object->find("type") : nullptr;
    const collie::Value* bindings = object ? object->find("bindings") : nullptr;
    if (!type || !bindings || !bindings->asArray()) {
        return invalid("expected an object with \"type\" and a list of \"bindings\"");
    }
    for (const auto& [key, ignored] : *object) {
        if (key != "type" && key != "bindings") {
            return invalid(std::format("unknown entry \"{}\"", key));
        }
    }
    if (*type == collie::Value("button")) {
        action.type = ActionType::Button;
    } else if (*type == collie::Value("axis")) {
        action.type = ActionType::Axis;
    } else if (*type == collie::Value("vector")) {
        action.type = ActionType::Vector;
    } else {
        return invalid("\"type\" must be \"button\", \"axis\", or \"vector\"");
    }
    for (const collie::Value& binding : *bindings->asArray()) {
        MUTT_TRY_ASSIGN(Binding parsed, readBinding(binding, action.type));
        action.bindings.push_back(std::move(parsed));
    }
    return action;
}

}  // namespace

Result<Source> parseSource(std::string_view name) {
    const std::size_t colon = name.find(':');
    if (colon != std::string_view::npos) {
        const std::string_view device = name.substr(0, colon);
        const std::string_view input = name.substr(colon + 1);
        if (device == "key") {
            if (const auto key = newfoundland::findKey(input)) {
                return Source(*key);
            }
        } else if (device == "mouse") {
            if (const auto button = newfoundland::findMouseButton(input)) {
                return Source(*button);
            }
        } else if (device == "pad") {
            if (input == "LeftStick") {
                return Source(Stick::Left);
            }
            if (input == "RightStick") {
                return Source(Stick::Right);
            }
            if (const auto button = newfoundland::findGamepadButton(input)) {
                return Source(*button);
            }
            if (const auto axis = newfoundland::findGamepadAxis(input)) {
                return Source(*axis);
            }
        }
    }
    return invalid(std::format("there is no input called \"{}\"", name));
}

Result<InputSettings> readInputSettings(const collie::Value& section) {
    InputSettings settings;
    const collie::Object* object = section.asObject();
    if (!object) {
        return invalid(std::format("input: expected an object, but got {}", section.typeName()));
    }
    for (const auto& [key, value] : *object) {
        if (key == "deadZone") {
            if (!value.isNumber() || !(value.number() >= 0.0 && value.number() < 1.0)) {
                return invalid("input: deadZone must be a number from 0 to less than 1");
            }
            settings.deadZone = static_cast<float>(value.number());
        } else if (key == "actions" && value.asObject()) {
            for (const auto& [name, description] : *value.asObject()) {
                auto action = readAction(name, description);
                if (!action) {
                    return std::move(action).error().withContext(std::format("input: action \"{}\"", name));
                }
                settings.actions.push_back(std::move(action).value());
            }
        } else {
            return invalid(std::format("input: unknown or invalid entry \"{}\"", key));
        }
    }
    return settings;
}

}  // namespace mutt::vizsla
