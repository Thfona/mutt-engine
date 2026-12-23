#include <charconv>
#include <cmath>
#include <format>
#include <nlohmann/json.hpp>

#include "mutt/collie/value.h"

// The only file that knows about JSON.

namespace mutt::collie {
namespace {

constexpr int maximumDepth = 200;

// Builds a Value while the text is being parsed, which also allows a limit on depth.
class Builder final : public nlohmann::json_sax<nlohmann::json> {
public:
    Value result;
    std::string error;

    bool null() override { return add(Value()); }
    bool boolean(bool value) override { return add(value); }
    bool number_integer(number_integer_t value) override { return add(static_cast<std::int64_t>(value)); }
    bool number_unsigned(number_unsigned_t value) override {
        if (value > static_cast<number_unsigned_t>(INT64_MAX)) {
            return add(static_cast<double>(value));
        }
        return add(static_cast<std::int64_t>(value));
    }
    bool number_float(number_float_t value, const string_t&) override { return add(value); }
    bool string(string_t& value) override { return add(std::move(value)); }
    bool binary(binary_t&) override { return false; }

    bool start_object(std::size_t) override { return open(Value(Object())); }
    bool key(string_t& value) override {
        const Object* object = stack_.back().value.asObject();
        if (object->contains(value)) {
            error = std::format("the key \"{}\" appears twice in one object", value);
            return false;
        }
        stack_.back().key = std::move(value);
        return true;
    }
    bool end_object() override { return close(); }
    bool start_array(std::size_t) override { return open(Value(Array())); }
    bool end_array() override { return close(); }

    bool parse_error(std::size_t, const std::string&, const nlohmann::detail::exception& exception) override {
        // "[json.exception.parse_error.101] parse error at line 1, column 2: ..."
        error = exception.what();
        if (const auto end = error.find("] "); end != std::string::npos) {
            error.erase(0, end + 2);
        }
        return false;
    }

private:
    struct Level {
        Value value;
        std::string key;
    };

    bool add(Value value) {
        if (stack_.empty()) {
            result = std::move(value);
        } else if (Level& level = stack_.back(); Array* array = level.value.asArray()) {
            array->push_back(std::move(value));
        } else {
            level.value.asObject()->set(level.key, std::move(value));
        }
        return true;
    }

    bool open(Value value) {
        if (stack_.size() >= maximumDepth) {
            error = "the data is nested too deeply";
            return false;
        }
        stack_.push_back({std::move(value), {}});
        return true;
    }

    bool close() {
        Value value = std::move(stack_.back().value);
        stack_.pop_back();
        return add(std::move(value));
    }

    std::vector<Level> stack_;
};

class Writer {
public:
    std::string text;
    std::string error;

    void write(const Value& value, int indent) {
        switch (value.type()) {
            case Value::Type::Null: text += "null"; break;
            case Value::Type::Bool: text += *value.asBool() ? "true" : "false"; break;
            case Value::Type::Int: number(*value.asInt()); break;
            case Value::Type::Float:
                if (!std::isfinite(value.number())) {
                    error = "a number is infinite or not a number, which cannot be saved";
                    return;
                }
                number(value.number());
                break;
            case Value::Type::String: string(*value.asString()); break;
            case Value::Type::Array: array(*value.asArray(), indent); break;
            case Value::Type::Object: object(*value.asObject(), indent); break;
        }
    }

private:
    template <class T>
    void number(T value) {
        char buffer[32];
        // Without a precision, this is the shortest text that reads back exactly.
        text.append(buffer, std::to_chars(buffer, buffer + sizeof(buffer), value).ptr);
    }

    void string(const std::string& value) {
        try {
            text += nlohmann::json(value).dump();
        } catch (const nlohmann::json::exception&) {
            error = "a text is not valid UTF-8";
        }
    }

    void newLine(int indent) {
        text += '\n';
        text.append(static_cast<std::size_t>(indent) * 2, ' ');
    }

    // Lists of plain values stay on one line, so that vectors and tile rows are readable.
    static bool fitsOneLine(const Array& array) {
        for (const Value& value : array) {
            if (value.asArray() || value.asObject()) {
                return false;
            }
        }
        return true;
    }

    void array(const Array& array, int indent) {
        const bool oneLine = fitsOneLine(array);
        text += '[';
        bool first = true;
        for (const Value& value : array) {
            if (!first) {
                text += oneLine ? ", " : ",";
            }
            first = false;
            if (!oneLine) {
                newLine(indent + 1);
            }
            write(value, indent + 1);
        }
        if (!oneLine) {
            newLine(indent);
        }
        text += ']';
    }

    void object(const Object& object, int indent) {
        if (object.empty()) {
            text += "{}";
            return;
        }
        text += '{';
        bool first = true;
        for (const auto& [key, value] : object) {
            if (!first) {
                text += ',';
            }
            first = false;
            newLine(indent + 1);
            string(key);
            text += ": ";
            write(value, indent + 1);
        }
        newLine(indent);
        text += '}';
    }
};

}  // namespace

Result<Value> parse(std::string_view text, Format) {
    Builder builder;
    try {
        if (nlohmann::json::sax_parse(text, &builder)) {
            return std::move(builder.result);
        }
    } catch (const std::exception& exception) {
        builder.error = exception.what();
    }
    return Error(ErrorCode::InvalidData, builder.error.empty() ? "invalid JSON" : builder.error);
}

Result<std::string> write(const Value& value, Format) {
    Writer writer;
    writer.write(value, 0);
    if (!writer.error.empty()) {
        return Error(ErrorCode::InvalidData, writer.error);
    }
    writer.text += '\n';
    return std::move(writer.text);
}

}  // namespace mutt::collie
