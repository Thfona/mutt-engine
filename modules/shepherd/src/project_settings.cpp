#include "mutt/shepherd/project_settings.h"

#include <algorithm>
#include <cmath>
#include <format>

namespace mutt::shepherd {
namespace {

using collie::Array;
using collie::Object;
using collie::Value;

// The list of layers. A section without one has the layer "default".
Array& layersOf(Object& section) {
    Value* layers = section.find("layers");
    if (!layers || !layers->asArray()) {
        layers = &section.set("layers", Array{"default"});
    }
    return *layers->asArray();
}

// Removes an entry that has become empty, so that the file stays short.
template <class Is>
void eraseIfEmpty(Object& section, std::string_view key, Is is) {
    if (const Value* value = section.find(key); value && is(*value)) {
        section.erase(key);
    }
}

bool isPair(const Value& pair, std::string_view a, std::string_view b) {
    const Array* names = pair.asArray();
    return names && names->size() == 2 &&
           (((*names)[0] == Value(a) && (*names)[1] == Value(b)) || ((*names)[0] == Value(b) && (*names)[1] == Value(a)));
}

}  // namespace

Result<void> changeProject(Document& document, std::string name, const std::function<void(Object& file)>& make) {
    const Engine& engine = document.engine();
    const std::string path = newfoundland::joinPath(engine.project().folder, "project.mutt");
    MUTT_TRY_ASSIGN(const std::string before, document.engine().assets().files().readText(path));
    MUTT_TRY_ASSIGN(const Object old, collie::parseFile(before, "mutt.project", projectVersion));
    Object file = old;
    make(file);
    if (file == old) {
        return {};
    }
    MUTT_TRY_ASSIGN(std::string after, collie::write(std::move(file)));
    Command command{.name = std::move(name)};
    command.texts.push_back({"project.mutt", before, std::move(after)});
    return document.changeFiles(std::move(command));
}

Result<void> changeSection(Document& document, std::string name, std::string_view section, Object data) {
    return changeProject(document, std::move(name), [&](Object& file) {
        Value* sections = file.find("sections");
        if (!sections) {
            sections = &file.set("sections", Object());
        }
        if (Object* all = sections->asObject()) {
            all->set(section, std::move(data));
        }
    });
}

Result<void> renameLayer(Object& section, const std::string& from, const std::string& to) {
    Array& layers = layersOf(section);
    const auto layer = std::ranges::find(layers, Value(from));
    if (layer == layers.end()) {
        return Error(ErrorCode::NotFound, std::format("there is no layer \"{}\"", from));
    }
    if (from == to) {
        return {};
    }
    if (to.empty()) {
        return Error(ErrorCode::InvalidArgument, "a layer needs a name");
    }
    if (std::ranges::find(layers, Value(to)) != layers.end()) {
        return Error(ErrorCode::AlreadyExists, std::format("there is already a layer \"{}\"", to));
    }
    *layer = to;
    Object aliases;
    if (const Value* old = section.find("aliases"); old && old->asObject()) {
        aliases = *old->asObject();
    }
    aliases.erase(to);
    for (auto& [alias, current] : aliases) {
        if (current == Value(from)) {
            current = to;
        }
    }
    aliases.set(from, to);
    section.set("aliases", std::move(aliases));
    if (Value* ignore = section.find("ignore"); ignore && ignore->asArray()) {
        for (Value& pair : *ignore->asArray()) {
            if (Array* names = pair.asArray()) {
                std::ranges::replace(*names, Value(from), Value(to));
            }
        }
    }
    return {};
}

Result<void> removeLayer(Object& section, const std::string& name) {
    Array& layers = layersOf(section);
    if (layers.size() <= 1) {
        return Error(ErrorCode::InvalidArgument, "the last layer cannot be removed");
    }
    std::erase(layers, Value(name));
    if (Value* aliases = section.find("aliases"); aliases && aliases->asObject()) {
        Object kept;
        for (const auto& [alias, current] : *aliases->asObject()) {
            if (current != Value(name)) {
                kept.set(alias, current);
            }
        }
        *aliases = std::move(kept);
    }
    eraseIfEmpty(section, "aliases", [](const Value& value) { return value.asObject() && value.asObject()->empty(); });
    if (Value* ignore = section.find("ignore"); ignore && ignore->asArray()) {
        std::erase_if(*ignore->asArray(), [&](const Value& pair) {
            const Array* names = pair.asArray();
            return names && std::ranges::find(*names, Value(name)) != names->end();
        });
    }
    eraseIfEmpty(section, "ignore", [](const Value& value) { return value.asArray() && value.asArray()->empty(); });
    return {};
}

bool layersInteract(const Object& physics, std::string_view a, std::string_view b) {
    const Value* ignore = physics.find("ignore");
    const Array* pairs = ignore ? ignore->asArray() : nullptr;
    return !pairs || std::ranges::none_of(*pairs, [&](const Value& pair) { return isPair(pair, a, b); });
}

void setLayersInteract(Object& physics, const std::string& a, const std::string& b, bool interact) {
    Array pairs;
    if (const Value* ignore = physics.find("ignore"); ignore && ignore->asArray()) {
        pairs = *ignore->asArray();
    }
    std::erase_if(pairs, [&](const Value& pair) { return isPair(pair, a, b); });
    if (!interact) {
        pairs.emplace_back(Array{a, b});
    }
    physics.set("ignore", std::move(pairs));
    eraseIfEmpty(physics, "ignore", [](const Value& value) { return value.asArray() && value.asArray()->empty(); });
}

namespace {

using newfoundland::GamepadAxis;
using vizsla::ActionType;

bool isTrigger(GamepadAxis axis) { return axis == GamepadAxis::LeftTrigger || axis == GamepadAxis::RightTrigger; }

}  // namespace

std::vector<std::string> inputNames(ActionType type) {
    std::vector<std::string> names;
    if (type == ActionType::Vector) {
        return {"pad:LeftStick", "pad:RightStick"};
    }
    const auto add = [&](std::string_view device, std::string_view name) {
        names.push_back(std::string(device) + std::string(name));
    };
    for (int i = 1; i < static_cast<int>(newfoundland::Key::Count); ++i) {
        add("key:", keyName(static_cast<newfoundland::Key>(i)));
    }
    for (int i = 0; i < static_cast<int>(newfoundland::MouseButton::Count); ++i) {
        add("mouse:", mouseButtonName(static_cast<newfoundland::MouseButton>(i)));
    }
    for (int i = 0; i < static_cast<int>(newfoundland::GamepadButton::Count); ++i) {
        add("pad:", gamepadButtonName(static_cast<newfoundland::GamepadButton>(i)));
    }
    for (int i = 0; i < static_cast<int>(GamepadAxis::Count); ++i) {
        const auto axis = static_cast<GamepadAxis>(i);
        if (type == ActionType::Axis || isTrigger(axis)) {
            add("pad:", gamepadAxisName(axis));
        }
    }
    return names;
}

std::optional<std::string> recordedInput(std::span<const newfoundland::PlatformEvent> events, ActionType type) {
    for (const newfoundland::PlatformEvent& event : events) {
        if (const auto* axis = std::get_if<newfoundland::GamepadAxisEvent>(&event)) {
            // Sticks are never quite still.
            if (std::abs(axis->value) < 0.5f) {
                continue;
            }
            if (type == ActionType::Vector && !isTrigger(axis->axis)) {
                const bool left = axis->axis == GamepadAxis::LeftStickX || axis->axis == GamepadAxis::LeftStickY;
                return left ? "pad:LeftStick" : "pad:RightStick";
            }
            if (type == ActionType::Axis || (type == ActionType::Button && isTrigger(axis->axis))) {
                return "pad:" + std::string(gamepadAxisName(axis->axis));
            }
        } else if (type == ActionType::Vector) {
            continue;
        } else if (const auto* key = std::get_if<newfoundland::KeyEvent>(&event)) {
            if (key->down && !key->repeat && key->key != newfoundland::Key::Unknown) {
                return "key:" + std::string(keyName(key->key));
            }
        } else if (const auto* mouse = std::get_if<newfoundland::MouseButtonEvent>(&event)) {
            if (mouse->down) {
                return "mouse:" + std::string(mouseButtonName(mouse->button));
            }
        } else if (const auto* button = std::get_if<newfoundland::GamepadButtonEvent>(&event)) {
            if (button->down) {
                return "pad:" + std::string(gamepadButtonName(button->button));
            }
        }
    }
    return std::nullopt;
}

}  // namespace mutt::shepherd
