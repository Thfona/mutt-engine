#include "mutt/kelpie/tool.h"

#include <algorithm>
#include <format>

namespace mutt::kelpie {
namespace {

using collie::Array;
using collie::Object;
using collie::Value;

const char* describe(Argument::Type type) {
    switch (type) {
        case Argument::Type::Texts: return "a list of texts";
        case Argument::Type::Flag: return "true or false";
        case Argument::Type::Integer: return "a whole number";
        case Argument::Type::Number: return "a number";
        case Argument::Type::Point: return "a list of two numbers, such as [0, 1.5]";
        case Argument::Type::Map: return "an object";
        case Argument::Type::List: return "a list of objects";
        default: return "text";
    }
}

bool fits(Argument::Type type, const Value& value) {
    const Array* list = value.asArray();
    switch (type) {
        case Argument::Type::Texts:
            return list && std::ranges::all_of(*list, [](const Value& item) { return item.asString() != nullptr; });
        case Argument::Type::Flag: return value.asBool() != nullptr;
        case Argument::Type::Integer: return value.asInt() != nullptr;
        case Argument::Type::Number: return value.isNumber();
        case Argument::Type::Point: return list && list->size() == 2 && (*list)[0].isNumber() && (*list)[1].isNumber();
        case Argument::Type::Map: return value.asObject() != nullptr;
        case Argument::Type::List:
            return list && std::ranges::all_of(*list, [](const Value& item) { return item.asObject() != nullptr; });
        default: return value.asString() != nullptr;
    }
}

std::string joined(const std::vector<std::string>& texts) {
    std::string result;
    for (const std::string& text : texts) {
        result += (result.empty() ? "" : ", ") + text;
    }
    return result;
}

Object schemaOf(const std::vector<Argument>& arguments);

Object schemaOf(const Argument& argument) {
    Object schema;
    const auto items = [&](Object item) {
        schema.set("type", "array");
        schema.set("items", std::move(item));
    };
    const auto typed = [](const char* type) {
        Object item;
        item.set("type", type);
        return item;
    };
    switch (argument.type) {
        case Argument::Type::Texts: items(typed("string")); break;
        case Argument::Type::Flag: schema.set("type", "boolean"); break;
        case Argument::Type::Integer: schema.set("type", "integer"); break;
        case Argument::Type::Number: schema.set("type", "number"); break;
        case Argument::Type::Point:
            items(typed("number"));
            schema.set("minItems", 2);
            schema.set("maxItems", 2);
            break;
        case Argument::Type::Map: schema.set("type", "object"); break;
        case Argument::Type::List: items(schemaOf(argument.fields)); break;
        default: schema.set("type", "string"); break;
    }
    schema.set("description", argument.description);
    if (argument.min) {
        schema.set("minimum", *argument.min);
    }
    if (argument.max) {
        schema.set("maximum", *argument.max);
    }
    if (!argument.choices.empty()) {
        Array choices;
        for (const std::string& choice : argument.choices) {
            choices.emplace_back(choice);
        }
        schema.set("enum", std::move(choices));
    }
    return schema;
}

Object schemaOf(const std::vector<Argument>& arguments) {
    Object properties;
    Array required;
    for (const Argument& argument : arguments) {
        properties.set(argument.name, schemaOf(argument));
        if (argument.required) {
            required.emplace_back(argument.name);
        }
    }
    Object schema;
    schema.set("type", "object");
    schema.set("properties", std::move(properties));
    if (!required.empty()) {
        schema.set("required", std::move(required));
    }
    schema.set("additionalProperties", false);
    return schema;
}

// The owner is what has the arguments, such as the name of a tool.
Result<void> check(const std::vector<Argument>& arguments, const Object& values, const std::string& owner) {
    const auto wrong = [&](const std::string& problem) {
        std::vector<std::string> known;
        for (const Argument& argument : arguments) {
            known.push_back(argument.name + (argument.required ? " (required)" : ""));
        }
        return Error(ErrorCode::InvalidArgument,
                     std::format("{}. {} has {}", problem, owner,
                                 known.empty() ? "no arguments" : "the arguments " + joined(known)));
    };
    for (const auto& entry : values) {
        if (std::ranges::find(arguments, entry.first, &Argument::name) == arguments.end()) {
            return wrong(std::format("There is no argument \"{}\"", entry.first));
        }
    }
    for (const Argument& argument : arguments) {
        const Value* value = values.find(argument.name);
        if (!value) {
            if (argument.required) {
                return wrong(std::format("The argument \"{}\" is missing", argument.name));
            }
            continue;
        }
        if (!fits(argument.type, *value)) {
            return wrong(std::format("\"{}\" must be {}, not {}", argument.name, describe(argument.type),
                                     value->typeName()));
        }
        if ((argument.min && value->number() < *argument.min) || (argument.max && value->number() > *argument.max)) {
            const std::string range = argument.min && argument.max
                                          ? std::format("from {} to {}", *argument.min, *argument.max)
                                      : argument.min ? std::format("at least {}", *argument.min)
                                                     : std::format("at most {}", *argument.max);
            return wrong(std::format("\"{}\" must be {}", argument.name, range));
        }
        if (!argument.choices.empty() &&
            std::ranges::find(argument.choices, *value->asString()) == argument.choices.end()) {
            return wrong(std::format("\"{}\" must be one of {}", argument.name, joined(argument.choices)));
        }
        if (argument.type == Argument::Type::List) {
            std::size_t number = 0;
            for (const Value& item : *value->asArray()) {
                MUTT_TRY(check(argument.fields, *item.asObject(),
                               std::format("Number {} of \"{}\"", ++number, argument.name)));
            }
        }
    }
    return {};
}

}  // namespace

std::string Arguments::text(std::string_view name) const {
    const Value* value = values_.get().find(name);
    const std::string* text = value ? value->asString() : nullptr;
    return text ? *text : std::string();
}

std::vector<std::string> Arguments::texts(std::string_view name) const {
    std::vector<std::string> texts;
    const Value* value = values_.get().find(name);
    if (const Array* list = value ? value->asArray() : nullptr) {
        for (const Value& item : *list) {
            texts.push_back(*item.asString());
        }
    }
    return texts;
}

bool Arguments::flag(std::string_view name) const {
    const Value* value = values_.get().find(name);
    const bool* flag = value ? value->asBool() : nullptr;
    return flag && *flag;
}

std::int64_t Arguments::integer(std::string_view name, std::int64_t missing) const {
    const Value* value = values_.get().find(name);
    const std::int64_t* number = value ? value->asInt() : nullptr;
    return number ? *number : missing;
}

double Arguments::number(std::string_view name, double missing) const {
    const Value* value = values_.get().find(name);
    return value && value->isNumber() ? value->number() : missing;
}

Vec2 Arguments::point(std::string_view name, Vec2 missing) const {
    const Value* value = values_.get().find(name);
    const Array* list = value ? value->asArray() : nullptr;
    if (!list || list->size() != 2) {
        return missing;
    }
    return {static_cast<float>((*list)[0].number()), static_cast<float>((*list)[1].number())};
}

const Object& Arguments::map(std::string_view name) const {
    static const Object none;
    const Value* value = values_.get().find(name);
    return value && value->asObject() ? *value->asObject() : none;
}

std::vector<Arguments> Arguments::list(std::string_view name) const {
    std::vector<Arguments> list;
    const Value* value = values_.get().find(name);
    if (const Array* items = value ? value->asArray() : nullptr) {
        for (const Value& item : *items) {
            list.emplace_back(*item.asObject());
        }
    }
    return list;
}

Object schemaOf(const Tool& tool) { return schemaOf(tool.arguments); }

Result<void> checkArguments(const Tool& tool, const Object& values) { return check(tool.arguments, values, tool.name); }

}  // namespace mutt::kelpie
