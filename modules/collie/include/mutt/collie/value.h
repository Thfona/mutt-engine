#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

#include "mutt/basenji/result.h"

// An engine-owned tree of plain data. Serialization code works with it and never sees JSON (DAT-009).
// See docs/specs/collie.md §2.

namespace mutt::collie {

class Value;

// Keys keep the order in which they were added.
class Object {
public:
    using Entry = std::pair<std::string, Value>;

    Value* find(std::string_view key);
    const Value* find(std::string_view key) const;
    bool contains(std::string_view key) const { return find(key) != nullptr; }
    // Replaces the value of an existing key, or adds the key at the end.
    Value& set(std::string_view key, Value value);
    bool erase(std::string_view key);

    // Defined below, because they need the complete Value.
    std::size_t size() const;
    bool empty() const;
    // The caller could change the keys.
    std::vector<Entry>::iterator begin();
    std::vector<Entry>::iterator end();
    std::vector<Entry>::const_iterator begin() const;
    std::vector<Entry>::const_iterator end() const;

    friend bool operator==(const Object&, const Object&);

private:
    // Finds entries by their key once there are many. Only made while the object is built, so that several threads can read
    // an object. A copy makes its own.
    struct Hash {
        using is_transparent = void;
        std::size_t operator()(std::string_view text) const { return std::hash<std::string_view>()(text); }
    };
    struct Index {
        using Places = std::unordered_map<std::string, std::size_t, Hash, std::equal_to<>>;
        std::unique_ptr<Places> places{};
        Index() = default;
        ~Index() = default;
        Index(const Index&) {}
        Index& operator=(const Index&) {
            places.reset();
            return *this;
        }
        Index(Index&&) noexcept = default;
        Index& operator=(Index&&) noexcept = default;
    };
    std::vector<Entry> entries_;
    Index index_;
};

using Array = std::vector<Value>;

class Value {
public:
    enum class Type { Null, Bool, Int, Float, String, Array, Object };

    Value() = default;
    Value(std::nullptr_t) {}
    Value(bool value) : data_(value) {}
    Value(std::int64_t value) : data_(value) {}
    Value(int value) : data_(std::int64_t{value}) {}
    Value(double value) : data_(value) {}
    // Stored so that it is written with the shortest text that reads back as the same float: 0.1, not
    // 0.10000000149011612.
    Value(float value);
    Value(std::string value) : data_(std::move(value)) {}
    Value(std::string_view value) : data_(std::string(value)) {}
    Value(const char* value) : data_(std::string(value)) {}
    Value(Array value) : data_(std::move(value)) {}
    Value(Object value) : data_(std::move(value)) {}

    Type type() const { return static_cast<Type>(data_.index()); }
    // "null", "true or false", "a number", "text", "a list", or "an object", for error messages.
    std::string_view typeName() const;

    bool isNull() const { return type() == Type::Null; }
    bool isNumber() const { return type() == Type::Int || type() == Type::Float; }

    // Each returns nullptr if the value has another type.
    const bool* asBool() const { return std::get_if<bool>(&data_); }
    const std::int64_t* asInt() const { return std::get_if<std::int64_t>(&data_); }
    const std::string* asString() const { return std::get_if<std::string>(&data_); }
    const Array* asArray() const { return std::get_if<Array>(&data_); }
    Array* asArray() { return std::get_if<Array>(&data_); }
    const Object* asObject() const { return std::get_if<Object>(&data_); }
    Object* asObject() { return std::get_if<Object>(&data_); }
    // The number as a double, or 0 for anything else.
    double number() const;

    friend bool operator==(const Value&, const Value&) = default;

private:
    std::variant<std::monostate, bool, std::int64_t, double, std::string, Array, Object> data_;
};

inline std::size_t Object::size() const {
    return entries_.size();
}
inline bool Object::empty() const {
    return entries_.empty();
}
inline std::vector<Object::Entry>::iterator Object::begin() {
    index_.places.reset();
    return entries_.begin();
}
inline std::vector<Object::Entry>::iterator Object::end() {
    return entries_.end();
}
inline std::vector<Object::Entry>::const_iterator Object::begin() const {
    return entries_.begin();
}
inline std::vector<Object::Entry>::const_iterator Object::end() const {
    return entries_.end();
}

inline bool operator==(const Object& a, const Object& b) {
    return a.entries_ == b.entries_;
}

enum class Format { Json };

Result<Value> parse(std::string_view text, Format format = Format::Json);
// The same data always gives the same text. NaN and infinity are errors.
Result<std::string> write(const Value& value, Format format = Format::Json);

class Migrations;
// The "version" entry of a file. Empty if there is none.
std::optional<int> versionOf(std::string_view text);
// Parses a file and checks its "format" and "version" entries (docs/specs/collie.md §4). Older versions are converted if
// there are migrations for them. savedVersion receives the version in the text.
Result<Object> parseFile(std::string_view text, std::string_view format, int currentVersion,
                         const Migrations* migrations = nullptr, int* savedVersion = nullptr);
// Starts a file with its "format" and "version" entries.
Object makeFile(std::string_view format, int version);

}  // namespace mutt::collie
