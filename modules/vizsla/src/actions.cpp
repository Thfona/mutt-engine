#include "mutt/vizsla/actions.h"

#include <algorithm>
#include <format>
#include <utility>

#include "mutt/beagle/log.h"

namespace mutt::vizsla {
namespace {

using newfoundland::GamepadAxis;
using newfoundland::GamepadButton;
using newfoundland::Key;
using newfoundland::MouseButton;

Error invalid(std::string text) { return Error(ErrorCode::InvalidData, std::move(text)); }

Result<Source> readSource(const collie::Value& value) {
    const std::string* name = value.asString();
    if (!name) {
        return invalid(std::format("expected the name of an input, but got {}", value.typeName()));
    }
    return parseSource(*name);
}

bool isStickAxis(const Source& source) {
    const auto* axis = std::get_if<GamepadAxis>(&source);
    return axis && *axis != GamepadAxis::LeftTrigger && *axis != GamepadAxis::RightTrigger;
}

constexpr std::pair<std::string_view, Stick> sticks[] = {{"LeftStick", Stick::Left}, {"RightStick", Stick::Right}};
constexpr std::pair<std::string_view, StickDirection::Side> sides[] = {{"Up", StickDirection::Side::Up},
                                                                       {"Down", StickDirection::Side::Down},
                                                                       {"Left", StickDirection::Side::Left},
                                                                       {"Right", StickDirection::Side::Right}};

GamepadAxis axisOf(Stick stick, bool horizontal) {
    if (stick == Stick::Left) {
        return horizontal ? GamepadAxis::LeftStickX : GamepadAxis::LeftStickY;
    }
    return horizontal ? GamepadAxis::RightStickX : GamepadAxis::RightStickY;
}

bool isHorizontal(StickDirection direction) {
    return direction.side == StickDirection::Side::Left || direction.side == StickDirection::Side::Right;
}

// The stick that a source is a part of.
std::optional<Stick> stickOf(const Source& source) {
    if (const auto* stick = std::get_if<Stick>(&source)) {
        return *stick;
    }
    if (const auto* direction = std::get_if<StickDirection>(&source)) {
        return direction->stick;
    }
    if (isStickAxis(source)) {
        const auto axis = std::get<GamepadAxis>(source);
        return axis == GamepadAxis::LeftStickX || axis == GamepadAxis::LeftStickY ? Stick::Left : Stick::Right;
    }
    return std::nullopt;
}

// The axis that a source moves along. Empty for a whole stick.
std::optional<GamepadAxis> axisOf(const Source& source) {
    if (const auto* direction = std::get_if<StickDirection>(&source)) {
        return axisOf(direction->stick, isHorizontal(*direction));
    }
    const auto* axis = std::get_if<GamepadAxis>(&source);
    return axis ? std::optional(*axis) : std::nullopt;
}

constexpr std::size_t firstMouseButton = static_cast<std::size_t>(Key::Count);
constexpr std::size_t firstGamepadButton = firstMouseButton + static_cast<std::size_t>(MouseButton::Count);
constexpr std::size_t firstGamepadAxis = firstGamepadButton + static_cast<std::size_t>(GamepadButton::Count);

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
            MUTT_LOG_WARN("vizsla", "input: action \"{}\": unknown entry \"{}\" is ignored", name, key);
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

Result<void> readActions(const collie::Value& value, std::vector<Action>& actions) {
    if (!value.asObject()) {
        return invalid(std::format("input: \"actions\" must be an object, but it is {}", value.typeName()));
    }
    for (const auto& [name, description] : *value.asObject()) {
        auto action = readAction(name, description);
        if (!action) {
            return std::move(action).error().withContext(std::format("input: action \"{}\"", name));
        }
        // The project can replace the built-in actions of the UI.
        const auto it = std::ranges::find(actions, name, &Action::name);
        if (it != actions.end()) {
            if (it->type != action->type) {
                return invalid(std::format("input: action \"{}\" is used by the UI, which needs another type", name));
            }
            *it = std::move(action).value();
        } else {
            actions.push_back(std::move(action).value());
        }
    }
    return {};
}

Result<Blocks> readBlocks(const collie::Value& value) {
    constexpr std::pair<const char*, Blocks> choices[] = {
        {"nothing", Blocks::Nothing}, {"bound", Blocks::Bound}, {"all", Blocks::All}};
    for (const auto& [name, blocks] : choices) {
        if (value == collie::Value(name)) {
            return blocks;
        }
    }
    return invalid("\"blocks\" must be \"nothing\", \"bound\", or \"all\"");
}

Result<void> readContext(const std::string& name, const collie::Value& value, InputSettings& settings) {
    if (name == defaultContext) {
        return invalid("the actions of the default context belong into \"actions\", outside of \"contexts\"");
    }
    if (!value.asObject()) {
        return invalid(std::format("expected an object, but got {}", value.typeName()));
    }
    auto it = std::ranges::find(settings.contexts, name, &InputContext::name);
    if (it == settings.contexts.end()) {
        it = settings.contexts.insert(it, InputContext{name, Blocks::Bound, {}});
    }
    for (const auto& [key, entry] : *value.asObject()) {
        if (key == "actions") {
            MUTT_TRY(readActions(entry, it->actions));
        } else if (key == "blocks" && name != uiContext) {
            MUTT_TRY_ASSIGN(it->blocks, readBlocks(entry));
        } else if (key == "blocks") {
            return invalid("\"blocks\" cannot be changed for the context of the UI");
        } else {
            MUTT_LOG_WARN("vizsla", "input: context \"{}\": unknown entry \"{}\" is ignored", name, key);
        }
    }
    return {};
}

InputContext builtInUi() {
    using Side = StickDirection::Side;
    const auto direction = [](const char* name, Key key, GamepadButton button, Side side) {
        return Action{name, ActionType::Button,
                      {{key, std::nullopt}, {button, std::nullopt}, {StickDirection{Stick::Left, side}, std::nullopt}}};
    };
    return {std::string(uiContext), Blocks::Bound,
            {direction("uiUp", Key::Up, GamepadButton::DPadUp, Side::Up),
             direction("uiDown", Key::Down, GamepadButton::DPadDown, Side::Down),
             direction("uiLeft", Key::Left, GamepadButton::DPadLeft, Side::Left),
             direction("uiRight", Key::Right, GamepadButton::DPadRight, Side::Right),
             {"uiAccept", ActionType::Button,
              {{Key::Enter, std::nullopt}, {Key::Space, std::nullopt}, {GamepadButton::South, std::nullopt},
               {Key::NumpadEnter, std::nullopt}}},
             {"uiCancel", ActionType::Button, {{Key::Escape, std::nullopt}, {GamepadButton::East, std::nullopt}}}}};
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
            for (const auto& [stickName, stick] : sticks) {
                if (input == stickName) {
                    return Source(stick);
                }
                for (const auto& [sideName, side] : sides) {
                    if (input.starts_with(stickName) && input.substr(stickName.size()) == sideName) {
                        return Source(StickDirection{stick, side});
                    }
                }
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

std::string sourceName(const Source& source) {
    struct Name {
        std::string operator()(Key key) const { return std::format("key:{}", newfoundland::keyName(key)); }
        std::string operator()(MouseButton button) const {
            return std::format("mouse:{}", newfoundland::mouseButtonName(button));
        }
        std::string operator()(GamepadButton button) const {
            return std::format("pad:{}", newfoundland::gamepadButtonName(button));
        }
        std::string operator()(GamepadAxis axis) const {
            return std::format("pad:{}", newfoundland::gamepadAxisName(axis));
        }
        std::string operator()(Stick stick) const {
            return std::format("pad:{}", sticks[static_cast<std::size_t>(stick)].first);
        }
        std::string operator()(StickDirection direction) const {
            return (*this)(direction.stick) + std::string(sides[static_cast<std::size_t>(direction.side)].first);
        }
    };
    return std::visit(Name{}, source);
}

bool overlap(const Source& a, const Source& b) {
    if (a == b) {
        return true;
    }
    if (const auto stick = stickOf(a); !stick || stick != stickOf(b)) {
        return false;
    }
    if (std::holds_alternative<Stick>(a) || std::holds_alternative<Stick>(b)) {
        return true;
    }
    // Two different directions are never used together, but an axis has both.
    return axisOf(a) == axisOf(b) &&
           !(std::holds_alternative<StickDirection>(a) && std::holds_alternative<StickDirection>(b));
}

InputSet inputsOf(const Source& source) {
    struct Inputs {
        InputSet operator()(Key key) const { return one(static_cast<std::size_t>(key)); }
        InputSet operator()(MouseButton button) const {
            return one(firstMouseButton + static_cast<std::size_t>(button));
        }
        InputSet operator()(GamepadButton button) const {
            return one(firstGamepadButton + static_cast<std::size_t>(button));
        }
        InputSet operator()(GamepadAxis axis) const { return one(firstGamepadAxis + static_cast<std::size_t>(axis)); }
        InputSet operator()(Stick stick) const { return (*this)(axisOf(stick, true)) | (*this)(axisOf(stick, false)); }
        InputSet operator()(StickDirection direction) const {
            return (*this)(axisOf(direction.stick, isHorizontal(direction)));
        }
        static InputSet one(std::size_t index) { return InputSet().set(index); }
    };
    return std::visit(Inputs{}, source);
}

InputSet allMouseButtons() {
    InputSet result;
    for (int button = 0; button < static_cast<int>(MouseButton::Count); ++button) {
        result |= inputsOf(static_cast<MouseButton>(button));
    }
    return result;
}

InputSet allKeys() {
    InputSet result;
    for (int key = 1; key < static_cast<int>(Key::Count); ++key) {
        result |= inputsOf(static_cast<Key>(key));
    }
    return result;
}

Result<void> checkBinding(const Binding& binding, ActionType type) {
    if (binding.negative) {
        if (type != ActionType::Axis) {
            return invalid("only an axis can have a binding with several parts, which are \"negative\" and \"positive\"");
        }
        for (const Source& part : {binding.positive, *binding.negative}) {
            if (std::holds_alternative<Stick>(part) || isStickAxis(part)) {
                return invalid("\"negative\" and \"positive\" must be buttons, triggers, or directions of a stick");
            }
        }
        return {};
    }
    const bool stick = std::holds_alternative<Stick>(binding.positive);
    if (type == ActionType::Vector && !stick) {
        return invalid(std::format("\"{}\" is not a stick, which a vector needs", sourceName(binding.positive)));
    }
    if (type != ActionType::Vector && stick) {
        return invalid(std::format("\"{}\" can only be bound to a vector", sourceName(binding.positive)));
    }
    if (type == ActionType::Button && isStickAxis(binding.positive)) {
        return invalid(std::format("\"{}\" can only be bound to an axis", sourceName(binding.positive)));
    }
    return {};
}

Result<Binding> readBinding(const collie::Value& value, ActionType type) {
    Binding binding;
    if (const collie::Object* object = value.asObject()) {
        const collie::Value* negative = object->find("negative");
        const collie::Value* positive = object->find("positive");
        if (!negative || !positive || object->size() != 2) {
            return invalid("a binding with several parts needs \"negative\" and \"positive\", and nothing else");
        }
        MUTT_TRY_ASSIGN(binding.positive, readSource(*positive));
        MUTT_TRY_ASSIGN(binding.negative, readSource(*negative));
    } else {
        MUTT_TRY_ASSIGN(binding.positive, readSource(value));
    }
    MUTT_TRY(checkBinding(binding, type));
    return binding;
}

collie::Value writeBinding(const Binding& binding) {
    if (!binding.negative) {
        return sourceName(binding.positive);
    }
    collie::Object parts;
    parts.set("negative", sourceName(*binding.negative));
    parts.set("positive", sourceName(binding.positive));
    return parts;
}

Result<InputSettings> readInputSettings(const collie::Value& section) {
    InputSettings settings;
    settings.contexts = {{std::string(defaultContext), Blocks::Bound, {}}, builtInUi()};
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
        } else if (key == "actions") {
            MUTT_TRY(readActions(value, settings.contexts[0].actions));
        } else if (key == "contexts" && value.asObject()) {
            for (const auto& [name, context] : *value.asObject()) {
                if (auto result = readContext(name, context, settings); !result) {
                    return std::move(result).error().withContext(std::format("input: context \"{}\"", name));
                }
            }
        } else if (key == "contexts") {
            return invalid("input: \"contexts\" must be an object");
        } else {
            MUTT_LOG_WARN("vizsla", "input: unknown entry \"{}\" is ignored", key);
        }
    }
    return settings;
}

}  // namespace mutt::vizsla
