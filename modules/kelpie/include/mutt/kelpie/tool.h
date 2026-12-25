#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "mutt/basenji/math.h"
#include "mutt/basenji/result.h"
#include "mutt/collie/value.h"

// What an assistant can call. See docs/specs/kelpie.md §2.

namespace mutt::kelpie {

// Described once, for the assistant and for the check of what it sends.
struct Argument {
    // A Map has any keys. A List has objects with the given fields.
    enum class Type { Text, Texts, Flag, Integer, Number, Point, Map, List };
    std::string name;
    Type type = Type::Text;
    std::string description;
    bool required = false;
    std::optional<double> min{};
    std::optional<double> max{};
    std::vector<std::string> choices{};
    std::vector<Argument> fields{};
};

// Arguments that were checked, so that values have the right type.
class Arguments {
public:
    explicit Arguments(const collie::Object& values) : values_(values) {}

    // Empty if it is missing.
    std::string text(std::string_view name) const;
    std::vector<std::string> texts(std::string_view name) const;
    bool flag(std::string_view name) const;
    bool has(std::string_view name) const { return values_.get().contains(name); }
    std::int64_t integer(std::string_view name, std::int64_t missing) const;
    double number(std::string_view name, double missing) const;
    Vec2 point(std::string_view name, Vec2 missing) const;
    const collie::Object& map(std::string_view name) const;
    std::vector<Arguments> list(std::string_view name) const;

private:
    std::reference_wrapper<const collie::Object> values_;
};

struct Reply {
    // An object, or nothing.
    collie::Value data{};
    std::string text{};
    // A PNG file.
    std::vector<std::byte> picture{};
};

struct Tool {
    std::string name;
    std::string title;
    std::string description;
    std::vector<Argument> arguments{};
    // Whether it changes the project.
    bool changes = false;
    std::function<Result<Reply>(const Arguments&)> run{};
};

// The JSON Schema of the arguments.
collie::Object schemaOf(const Tool& tool);
// Says what is wrong in a way that helps to do better.
Result<void> checkArguments(const Tool& tool, const collie::Object& values);

}  // namespace mutt::kelpie
