#include "mutt/shepherd/project_settings.h"

#include <algorithm>
#include <cmath>
#include <format>

#include "mutt/basset/audio_settings.h"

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

// A layer is a name, or an object with one.
std::string_view nameOf(const Value& layer) {
    const Object* object = layer.asObject();
    const Value* name = object ? object->find("name") : &layer;
    return name && name->asString() ? std::string_view(*name->asString()) : std::string_view();
}
Array::iterator findLayer(Array& layers, std::string_view name) { return std::ranges::find(layers, name, nameOf); }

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
    const auto layer = findLayer(layers, from);
    if (layer == layers.end()) {
        return Error(ErrorCode::NotFound, std::format("there is no layer \"{}\"", from));
    }
    if (from == to) {
        return {};
    }
    if (to.empty()) {
        return Error(ErrorCode::InvalidArgument, "a layer needs a name");
    }
    if (findLayer(layers, to) != layers.end()) {
        return Error(ErrorCode::AlreadyExists, std::format("there is already a layer \"{}\"", to));
    }
    if (Object* object = layer->asObject()) {
        object->set("name", to);
    } else {
        *layer = to;
    }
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

std::vector<std::string> layerNames(const Object& section) {
    std::vector<std::string> names;
    const Value* layers = section.find("layers");
    if (const Array* list = layers ? layers->asArray() : nullptr) {
        for (const Value& layer : *list) {
            names.emplace_back(nameOf(layer));
        }
    }
    return names.empty() ? std::vector<std::string>{"default"} : names;
}

namespace {

// Whether the entry of a layer says this about it.
bool saysOfLayer(const Object& rendering, std::string_view name, std::string_view key, const Value& expected) {
    const Value* layers = rendering.find("layers");
    const Array* list = layers ? layers->asArray() : nullptr;
    return list && std::ranges::any_of(*list, [&](const Value& layer) {
        const Value* found = layer.asObject() ? layer.asObject()->find(key) : nullptr;
        return found && *found == expected && nameOf(layer) == name;
    });
}

// Without a value, the entry does not say it any more. An entry that says nothing is only a name.
void sayOfLayer(Object& rendering, std::string_view name, std::string_view key, std::optional<Value> value) {
    Array& layers = layersOf(rendering);
    const auto layer = findLayer(layers, name);
    if (layer == layers.end()) {
        return;
    }
    Object entry;
    if (const Object* before = layer->asObject()) {
        entry = *before;
    } else {
        entry.set("name", std::string(name));
    }
    if (value) {
        entry.set(key, std::move(*value));
    } else {
        entry.erase(key);
    }
    *layer = entry.size() > 1 ? Value(std::move(entry)) : Value(std::string(name));
}

}  // namespace

bool isVerticalLayer(const Object& rendering, std::string_view name) {
    return saysOfLayer(rendering, name, "sort", Value("vertical"));
}

void setVerticalLayer(Object& rendering, std::string_view name, bool vertical) {
    sayOfLayer(rendering, name, "sort", vertical ? std::optional(Value("vertical")) : std::nullopt);
}

bool isLitLayer(const Object& rendering, std::string_view name) {
    return !saysOfLayer(rendering, name, "lit", Value(false));
}

void setLitLayer(Object& rendering, std::string_view name, bool lit) {
    sayOfLayer(rendering, name, "lit", lit ? std::nullopt : std::optional(Value(false)));
}

void moveLayer(Object& section, std::size_t from, std::size_t to) {
    Array& layers = layersOf(section);
    if (from >= layers.size() || to >= layers.size()) {
        return;
    }
    Value layer = std::move(layers[from]);
    layers.erase(layers.begin() + static_cast<std::ptrdiff_t>(from));
    layers.insert(layers.begin() + static_cast<std::ptrdiff_t>(to), std::move(layer));
}

Result<void> removeLayer(Object& section, const std::string& name) {
    Array& layers = layersOf(section);
    if (layers.size() <= 1) {
        return Error(ErrorCode::InvalidArgument, "the last layer cannot be removed");
    }
    std::erase_if(layers, [&](const Value& layer) { return nameOf(layer) == name; });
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

namespace {

const Object* contextsOf(const Object& input) {
    const Value* contexts = input.find("contexts");
    return contexts ? contexts->asObject() : nullptr;
}

bool isBuiltInContext(std::string_view name) { return name == vizsla::defaultContext || name == vizsla::uiContext; }

// Gives an entry another key, in the same place.
void renameKey(Object& object, const std::string& from, const std::string& to) {
    Object renamed;
    for (const auto& [key, value] : object) {
        renamed.set(key == from ? to : key, value);
    }
    object = std::move(renamed);
}

Result<void> checkLanguage(const Object& localization, const std::string& name) {
    if (name.empty()) {
        return Error(ErrorCode::InvalidArgument, "a language needs a name, such as \"en\" or \"pt-BR\"");
    }
    const std::vector<Language> languages = languagesOf(localization);
    if (std::ranges::find(languages, name, &Language::name) != languages.end()) {
        return Error(ErrorCode::AlreadyExists, std::format("there is already a language \"{}\"", name));
    }
    return {};
}

Object builtInUiActions() {
    static const Object actions = [] {
        const auto settings = vizsla::readInputSettings(Object());
        constexpr const char* types[] = {"button", "axis", "vector"};  // in the order of ActionType
        Object result;
        for (const vizsla::Action& action : settings->contexts[1].actions) {
            Array bindings;
            for (const vizsla::Binding& binding : action.bindings) {
                bindings.push_back(vizsla::writeBinding(binding));
            }
            Object entry;
            entry.set("type", types[static_cast<std::size_t>(action.type)]);
            entry.set("bindings", std::move(bindings));
            result.set(action.name, std::move(entry));
        }
        return result;
    }();
    return actions;
}

}  // namespace

bool isBuiltInGroup(std::string_view name) {
    static const basset::AudioSettings settings;
    return settings.groups.contains(name);
}

Result<void> renameGroup(Object& audio, const std::string& from, const std::string& to) {
    Value* groups = audio.find("groups");
    Object* all = groups ? groups->asObject() : nullptr;
    if (!all || !all->contains(from) || isBuiltInGroup(from)) {
        return Error(ErrorCode::InvalidArgument, std::format("\"{}\" cannot be renamed", from));
    }
    if (to.empty() || to == "master") {
        return Error(ErrorCode::InvalidArgument, std::format("a group cannot be called \"{}\"", to));
    }
    if (to != from && (all->contains(to) || isBuiltInGroup(to))) {
        return Error(ErrorCode::AlreadyExists, std::format("there is already a group \"{}\"", to));
    }
    renameKey(*all, from, to);
    return {};
}

std::vector<Language> languagesOf(const Object& localization) {
    std::vector<Language> result;
    const Value* languages = localization.find("languages");
    if (languages && languages->asObject()) {
        for (const auto& [name, value] : *languages->asObject()) {
            const auto file = collie::readAssetReference(value);
            result.push_back({name, file ? *file : collie::AssetReference()});
        }
    }
    return result;
}

std::string defaultLanguage(const Object& localization) {
    const Value* chosen = localization.find("default");
    const std::vector<Language> languages = languagesOf(localization);
    return chosen && chosen->asString() ? *chosen->asString() : languages.empty() ? std::string() : languages.front().name;
}

Result<void> addLanguage(Object& localization, const Language& language) {
    MUTT_TRY(checkLanguage(localization, language.name));
    Object file;
    if (language.file.id) {
        file.set("$asset", language.file.id.toString());
    }
    file.set("path", language.file.path);
    if (languagesOf(localization).empty()) {
        localization.set("default", language.name);
        localization.set("languages", Object());
    }
    localization.find("languages")->asObject()->set(language.name, std::move(file));
    return {};
}

Result<void> renameLanguage(Object& localization, const std::string& from, const std::string& to) {
    if (from == to) {
        return {};
    }
    MUTT_TRY(checkLanguage(localization, to));
    const std::string chosen = defaultLanguage(localization);
    if (Value* languages = localization.find("languages"); languages && languages->asObject()) {
        renameKey(*languages->asObject(), from, to);
    }
    localization.set("default", chosen == from ? to : chosen);
    return {};
}

void removeLanguage(Object& localization, const std::string& name) {
    const std::string chosen = defaultLanguage(localization);
    if (Value* languages = localization.find("languages"); languages && languages->asObject()) {
        languages->asObject()->erase(name);
    }
    const std::vector<Language> left = languagesOf(localization);
    if (left.empty()) {
        localization = {};
    } else if (chosen == name) {
        localization.set("default", left.front().name);
    }
}

std::vector<std::string> contextNames(const Object& input) {
    std::vector<std::string> names{std::string(vizsla::defaultContext), std::string(vizsla::uiContext)};
    if (const Object* contexts = contextsOf(input)) {
        for (const auto& [name, context] : *contexts) {
            if (!isBuiltInContext(name)) {
                names.push_back(name);
            }
        }
    }
    return names;
}

Result<void> addContext(Object& input, const std::string& name) {
    const std::vector<std::string> names = contextNames(input);
    if (name.empty()) {
        return Error(ErrorCode::InvalidArgument, "a context needs a name");
    }
    if (std::ranges::find(names, name) != names.end()) {
        return Error(ErrorCode::AlreadyExists, std::format("there is already a context \"{}\"", name));
    }
    Object contexts = contextsOf(input) ? *contextsOf(input) : Object();
    Object context;
    context.set("blocks", "bound");
    context.set("actions", Object());
    contexts.set(name, std::move(context));
    input.set("contexts", std::move(contexts));
    return {};
}

Result<void> renameContext(Object& input, const std::string& from, const std::string& to) {
    const std::vector<std::string> names = contextNames(input);
    if (isBuiltInContext(from) || std::ranges::find(names, from) == names.end() || to.empty()) {
        return Error(ErrorCode::InvalidArgument, std::format("\"{}\" cannot be renamed to \"{}\"", from, to));
    }
    if (to != from && std::ranges::find(names, to) != names.end()) {
        return Error(ErrorCode::AlreadyExists, std::format("there is already a context \"{}\"", to));
    }
    renameKey(*input.find("contexts")->asObject(), from, to);
    return {};
}

Result<void> removeContext(Object& input, const std::string& name) {
    if (isBuiltInContext(name)) {
        return Error(ErrorCode::InvalidArgument, std::format("\"{}\" cannot be removed", name));
    }
    if (Value* contexts = input.find("contexts"); contexts && contexts->asObject()) {
        contexts->asObject()->erase(name);
    }
    eraseIfEmpty(input, "contexts", [](const Value& value) { return value.asObject() && value.asObject()->empty(); });
    return {};
}

Object actionsOf(const Object& input, const std::string& name) {
    const Object* owner = &input;
    if (name != vizsla::defaultContext) {
        const Object* contexts = contextsOf(input);
        const Value* context = contexts ? contexts->find(name) : nullptr;
        owner = context ? context->asObject() : nullptr;
    }
    const Value* found = owner ? owner->find("actions") : nullptr;
    const Object* own = found ? found->asObject() : nullptr;
    if (name != vizsla::uiContext) {
        return own ? *own : Object();
    }
    Object actions = builtInUiActions();
    if (own) {
        for (const auto& [action, value] : *own) {
            actions.set(action, value);
        }
    }
    return actions;
}

void setActionsOf(Object& input, const std::string& name, Object actions) {
    if (name == vizsla::defaultContext) {
        input.set("actions", std::move(actions));
        return;
    }
    if (name == vizsla::uiContext) {
        Object changed;
        const Object usual = builtInUiActions();
        for (const auto& [action, value] : actions) {
            if (const Value* same = usual.find(action); !same || *same != value) {
                changed.set(action, value);
            }
        }
        actions = std::move(changed);
    }
    Object contexts = contextsOf(input) ? *contextsOf(input) : Object();
    const Value* old = contexts.find(name);
    Object context = old && old->asObject() ? *old->asObject() : Object();
    context.set("actions", actions);
    if (name == vizsla::uiContext && actions.empty()) {
        contexts.erase(name);
    } else {
        contexts.set(name, std::move(context));
    }
    input.set("contexts", std::move(contexts));
    eraseIfEmpty(input, "contexts", [](const Value& value) { return value.asObject() && value.asObject()->empty(); });
}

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
    if (type == ActionType::Button) {
        for (const char* stick : {"LeftStick", "RightStick"}) {
            for (const char* side : {"Up", "Down", "Left", "Right"}) {
                add("pad:", std::string(stick) + side);
            }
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
            if (type == ActionType::Button && !isTrigger(axis->axis)) {
                const std::string name(gamepadAxisName(axis->axis));  // such as LeftStickX
                const std::string stick = name.substr(0, name.size() - 1);
                const bool more = axis->value > 0.0f;
                return "pad:" + stick + (name.back() == 'X' ? (more ? "Right" : "Left") : (more ? "Up" : "Down"));
            }
            if (type != ActionType::Vector) {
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
        } else if (const auto* wheel = std::get_if<newfoundland::MouseWheelEvent>(&event)) {
            if (wheel->amount.y != 0.0f) {
                return wheel->amount.y > 0.0f ? "mouse:WheelUp" : "mouse:WheelDown";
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
