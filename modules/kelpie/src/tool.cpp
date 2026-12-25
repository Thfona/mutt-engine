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
        case Argument::Type::Integer: return "a whole number";
        case Argument::Type::Number: return "a number";
        case Argument::Type::Point: return "a list of two numbers, such as [0, 1.5]";
        default: return "text";
    }
}

bool fits(Argument::Type type, const Value& value) {
    switch (type) {
        case Argument::Type::Integer: return value.asInt() != nullptr;
        case Argument::Type::Number: return value.isNumber();
        case Argument::Type::Point: {
            const Array* list = value.asArray();
            return list && list->size() == 2 && (*list)[0].isNumber() && (*list)[1].isNumber();
        }
        default: return value.asString() != nullptr;
    }
}

Error wrong(const Tool& tool, const std::string& problem) {
    std::string known;
    for (const Argument& argument : tool.arguments) {
        known += (known.empty() ? "" : ", ") + argument.name + (argument.required ? " (required)" : "");
    }
    return Error(ErrorCode::InvalidArgument,
                 std::format("{}. {} has {}", problem, tool.name, known.empty() ? "no arguments" : "the arguments " + known));
}

}  // namespace

std::string Arguments::text(std::string_view name) const {
    const Value* value = values_.find(name);
    const std::string* text = value ? value->asString() : nullptr;
    return text ? *text : std::string();
}

std::int64_t Arguments::integer(std::string_view name, std::int64_t missing) const {
    const Value* value = values_.find(name);
    const std::int64_t* number = value ? value->asInt() : nullptr;
    return number ? *number : missing;
}

double Arguments::number(std::string_view name, double missing) const {
    const Value* value = values_.find(name);
    return value && value->isNumber() ? value->number() : missing;
}

Vec2 Arguments::point(std::string_view name, Vec2 missing) const {
    const Value* value = values_.find(name);
    const Array* list = value ? value->asArray() : nullptr;
    if (!list || list->size() != 2) {
        return missing;
    }
    return {static_cast<float>((*list)[0].number()), static_cast<float>((*list)[1].number())};
}

Object schemaOf(const Tool& tool) {
    Object properties;
    Array required;
    for (const Argument& argument : tool.arguments) {
        Object property;
        switch (argument.type) {
            case Argument::Type::Integer: property.set("type", "integer"); break;
            case Argument::Type::Number: property.set("type", "number"); break;
            case Argument::Type::Point: {
                property.set("type", "array");
                Object item;
                item.set("type", "number");
                property.set("items", std::move(item));
                property.set("minItems", 2);
                property.set("maxItems", 2);
                break;
            }
            default: property.set("type", "string"); break;
        }
        property.set("description", argument.description);
        if (argument.min) {
            property.set("minimum", *argument.min);
        }
        if (argument.max) {
            property.set("maximum", *argument.max);
        }
        properties.set(argument.name, std::move(property));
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

Result<void> checkArguments(const Tool& tool, const Object& values) {
    for (const auto& entry : values) {
        if (std::ranges::find(tool.arguments, entry.first, &Argument::name) == tool.arguments.end()) {
            return wrong(tool, std::format("There is no argument \"{}\"", entry.first));
        }
    }
    for (const Argument& argument : tool.arguments) {
        const Value* value = values.find(argument.name);
        if (!value) {
            if (argument.required) {
                return wrong(tool, std::format("The argument \"{}\" is missing", argument.name));
            }
            continue;
        }
        if (!fits(argument.type, *value)) {
            return wrong(tool, std::format("\"{}\" must be {}, not {}", argument.name, describe(argument.type),
                                           value->typeName()));
        }
        if ((argument.min && value->number() < *argument.min) || (argument.max && value->number() > *argument.max)) {
            const std::string range = argument.min && argument.max
                                          ? std::format("from {} to {}", *argument.min, *argument.max)
                                      : argument.min ? std::format("at least {}", *argument.min)
                                                     : std::format("at most {}", *argument.max);
            return wrong(tool, std::format("\"{}\" must be {}", argument.name, range));
        }
    }
    return {};
}

}  // namespace mutt::kelpie
