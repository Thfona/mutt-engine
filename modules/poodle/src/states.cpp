#include "mutt/poodle/states.h"

#include <algorithm>
#include <cmath>
#include <format>

#include "mutt/collie/value.h"

namespace mutt::poodle {
namespace {

using collie::Array;
using collie::Object;
using collie::Value;
using Parameter = AnimationStates::Parameter;
using Condition = AnimationStates::Condition;
using Decoded = AnimationStates::Decoded;

constexpr int version = 1;

Error invalid(std::string text) { return Error(ErrorCode::InvalidData, std::move(text)); }

template <class List>
std::optional<std::size_t> indexOf(const List& list, std::string_view name) {
    const auto it = std::ranges::find_if(list, [&](const auto& item) { return item.name == name; });
    return it == list.end() ? std::nullopt : std::optional(static_cast<std::size_t>(it - list.begin()));
}

// The text of an entry. Empty if it is missing or something else.
std::string textOf(const Object& object, std::string_view key) {
    const Value* value = object.find(key);
    const std::string* text = value ? value->asString() : nullptr;
    return text ? *text : std::string();
}

Result<std::vector<Parameter>> readParameters(const Object& file) {
    std::vector<Parameter> parameters;
    const Value* entry = file.find("parameters");
    if (!entry) {
        return parameters;
    }
    if (!entry->asObject()) {
        return invalid("parameters must be an object");
    }
    for (const auto& [name, value] : *entry->asObject()) {
        const std::string* text = value.asString();
        if (value.isNumber() && std::isfinite(value.number())) {
            parameters.push_back({name, Parameter::Kind::Number, value.number()});
        } else if (value.asBool()) {
            parameters.push_back({name, Parameter::Kind::Bool, *value.asBool() ? 1.0 : 0.0});
        } else if (text && *text == "trigger") {
            parameters.push_back({name, Parameter::Kind::Trigger, 0.0});
        } else {
            return invalid(std::format("the parameter \"{}\" must be a number, true, false, or \"trigger\"", name));
        }
    }
    return parameters;
}

Result<AnimationStates::State> readState(const std::string& name, const Value& value, const Decoded& data) {
    const Object* object = value.asObject();
    const Value* clip = object ? object->find("clip") : nullptr;
    if (!clip) {
        return invalid("a state needs a \"clip\"");
    }
    AnimationStates::State state{.name = name, .clipReference = {}, .speedFrom = {}, .clip = {}};
    MUTT_TRY_ASSIGN(state.clipReference, collie::readAssetReference(*clip));
    if (object->find("speedFrom")) {
        const std::string parameter = textOf(*object, "speedFrom");
        state.speedFrom = indexOf(data.parameters, parameter);
        if (!state.speedFrom || data.parameters[*state.speedFrom].kind != Parameter::Kind::Number) {
            return invalid(std::format("speedFrom must name a parameter that is a number, not \"{}\"", parameter));
        }
    }
    return state;
}

Result<Condition> readCondition(const Value& value, const Decoded& data) {
    const Array* list = value.asArray();
    const std::string* name = list && !list->empty() ? list->front().asString() : nullptr;
    if (!name || (list->size() != 1 && list->size() != 3)) {
        return invalid("a condition must be [trigger] or [parameter, comparison, value]");
    }
    const auto parameter = indexOf(data.parameters, *name);
    if (!parameter) {
        return invalid(std::format("there is no parameter called \"{}\"", *name));
    }
    const Parameter::Kind kind = data.parameters[*parameter].kind;
    if ((kind == Parameter::Kind::Trigger) != (list->size() == 1)) {
        return invalid(std::format("\"{}\" {}", *name,
                                   kind == Parameter::Kind::Trigger
                                       ? "is a trigger, so its condition is only its name"
                                       : "is not a trigger, so its condition needs a comparison and a value"));
    }
    if (kind == Parameter::Kind::Trigger) {
        return Condition{.parameter = *parameter, .test = Condition::Test::Equal, .value = 1.0};
    }
    // In the order of Test. The first two also work with true and false.
    constexpr std::string_view tests[] = {"==", "!=", "<", "<=", ">", ">="};
    const std::string* sign = (*list)[1].asString();
    const auto test = std::ranges::find(tests, sign ? std::string_view(*sign) : std::string_view());
    const bool isBool = kind == Parameter::Kind::Bool;
    if (test == std::end(tests) || (isBool && test - std::begin(tests) > 1)) {
        return invalid(std::format("\"{}\" cannot be compared with {}", *name, sign ? *sign : "this"));
    }
    const Value& other = (*list)[2];
    if (isBool ? !other.asBool() : !(other.isNumber() && std::isfinite(other.number()))) {
        return invalid(std::format("\"{}\" must be compared with {}", *name, isBool ? "true or false" : "a number"));
    }
    return Condition{.parameter = *parameter,
                     .test = static_cast<Condition::Test>(test - std::begin(tests)),
                     .value = isBool ? (*other.asBool() ? 1.0 : 0.0) : other.number()};
}

Result<AnimationStates::Transition> readTransition(const Value& value, const Decoded& data) {
    const Object* object = value.asObject();
    if (!object) {
        return invalid(std::format("expected an object, not {}", value.typeName()));
    }
    AnimationStates::Transition transition;
    if (const std::string from = textOf(*object, "from"); from != "*") {
        transition.from = indexOf(data.states, from);
        if (!transition.from) {
            return invalid(std::format("from: there is no state called \"{}\"", from));
        }
    }
    const std::string to = textOf(*object, "to");
    const auto target = indexOf(data.states, to);
    if (!target) {
        return invalid(std::format("to: there is no state called \"{}\"", to));
    }
    transition.to = *target;
    if (const Value* atEnd = object->find("atEnd")) {
        if (!atEnd->asBool()) {
            return invalid("atEnd must be true or false");
        }
        transition.atEnd = *atEnd->asBool();
    }
    if (const Value* when = object->find("when")) {
        if (!when->asArray()) {
            return invalid("when must be a list of conditions");
        }
        for (const Value& item : *when->asArray()) {
            MUTT_TRY_ASSIGN(Condition condition, readCondition(item, data));
            transition.when.push_back(condition);
        }
    }
    if (transition.when.empty() && !transition.atEnd) {
        return invalid("a transition needs a condition in \"when\", or \"atEnd\"");
    }
    return transition;
}

}  // namespace

bool AnimationStates::Condition::holds(double actual) const {
    switch (test) {
        case Test::Equal: return actual == value;
        case Test::NotEqual: return actual != value;
        case Test::Less: return actual < value;
        case Test::LessOrEqual: return actual <= value;
        case Test::Greater: return actual > value;
        case Test::GreaterOrEqual: return actual >= value;
    }
    return false;
}

std::optional<std::size_t> AnimationStates::findParameter(std::string_view name) const {
    return indexOf(data_.parameters, name);
}

std::optional<std::size_t> AnimationStates::findState(std::string_view name) const {
    return indexOf(data_.states, name);
}

Result<Decoded> StatesLoader::decode(std::span<const std::byte> bytes, const Value&) {
    const std::string_view text(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    MUTT_TRY_ASSIGN(const Object file, collie::parseFile(text, "mutt.states", version));
    Decoded data;
    MUTT_TRY_ASSIGN(data.parameters, readParameters(file));

    const Value* states = file.find("states");
    if (!states || !states->asObject() || states->asObject()->empty()) {
        return invalid("the file needs at least one state");
    }
    for (const auto& [name, value] : *states->asObject()) {
        if (name == "*" || name.empty()) {
            return invalid(std::format("a state cannot be called \"{}\"", name));
        }
        auto state = readState(name, value, data);
        if (!state) {
            return std::move(state).error().withContext(std::format("state \"{}\"", name));
        }
        data.states.push_back(std::move(state).value());
    }
    const std::string start = textOf(file, "start");
    const auto first = indexOf(data.states, start);
    if (!first) {
        return invalid(std::format("start: there is no state called \"{}\"", start));
    }
    data.start = *first;

    if (const Value* transitions = file.find("transitions")) {
        const Array* list = transitions->asArray();
        if (!list) {
            return invalid("transitions must be a list");
        }
        for (std::size_t i = 0; i < list->size(); ++i) {
            auto transition = readTransition((*list)[i], data);
            if (!transition) {
                return std::move(transition).error().withContext(std::format("transition {}", i + 1));
            }
            data.transitions.push_back(std::move(transition).value());
        }
    }
    return data;
}

labrador::AssetReferences StatesLoader::references(const Decoded& decoded) const {
    labrador::AssetReferences references;
    for (const AnimationStates::State& state : decoded.states) {
        references.assets.push_back(state.clipReference);
    }
    return references;
}

Result<std::unique_ptr<AnimationStates>> StatesLoader::finalize(Decoded decoded, labrador::LoadContext& context) {
    for (AnimationStates::State& state : decoded.states) {
        state.clip = context.load<Clip>(state.clipReference);
    }
    return std::make_unique<AnimationStates>(std::move(decoded));
}

labrador::AssetMemory AnimationStates::memoryUse() const {
    std::size_t bytes = data_.parameters.capacity() * sizeof(Parameter) + data_.states.capacity() * sizeof(State) +
                        data_.transitions.capacity() * sizeof(Transition);
    for (const Transition& transition : data_.transitions) {
        bytes += transition.when.capacity() * sizeof(Condition);
    }
    return {.main = bytes};
}

}  // namespace mutt::poodle
