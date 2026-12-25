#include "mutt/collie/value.h"

#include "mutt/collie/migrations.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <format>

namespace mutt::collie {

Value* Object::find(std::string_view key) {
    if (index_.places) {
        const auto found = index_.places->find(key);
        return found != index_.places->end() ? &entries_[found->second].second : nullptr;
    }
    const auto it = std::ranges::find(entries_, key, &Entry::first);
    return it != entries_.end() ? &it->second : nullptr;
}

const Value* Object::find(std::string_view key) const {
    return const_cast<Object*>(this)->find(key);
}

Value& Object::set(std::string_view key, Value value) {
    if (Value* existing = find(key)) {
        *existing = std::move(value);
        return *existing;
    }
    // Below this, looking at every entry is faster.
    constexpr std::size_t many = 32;
    if (index_.places) {
        index_.places->emplace(key, entries_.size());
    } else if (entries_.size() >= many) {
        index_.places = std::make_unique<Index::Places>();
        for (std::size_t i = 0; i < entries_.size(); ++i) {
            index_.places->emplace(entries_[i].first, i);
        }
        index_.places->emplace(key, entries_.size());
    }
    return entries_.emplace_back(std::string(key), std::move(value)).second;
}

bool Object::erase(std::string_view key) {
    index_.places.reset();
    return std::erase_if(entries_, [&](const Entry& entry) { return entry.first == key; }) != 0;
}

Value::Value(float value) {
    double widened = value;
    if (std::isfinite(value)) {
        char text[32];
        const auto end = std::to_chars(text, text + sizeof(text), value).ptr;
        std::from_chars(text, end, widened);
    }
    data_ = widened;
}

std::string_view Value::typeName() const {
    switch (type()) {
        case Type::Null: return "null";
        case Type::Bool: return "true or false";
        case Type::Int:
        case Type::Float: return "a number";
        case Type::String: return "text";
        case Type::Array: return "a list";
        case Type::Object: return "an object";
    }
    return "unknown";
}

double Value::number() const {
    if (const auto* integer = std::get_if<std::int64_t>(&data_)) {
        return static_cast<double>(*integer);
    }
    const auto* real = std::get_if<double>(&data_);
    return real ? *real : 0.0;
}

Object makeFile(std::string_view format, int version) {
    Object file;
    file.set("format", format);
    file.set("version", version);
    return file;
}

std::optional<int> versionOf(std::string_view text) {
    const auto value = parse(text);
    const Object* file = value ? value->asObject() : nullptr;
    const Value* version = file ? file->find("version") : nullptr;
    const std::int64_t* number = version ? version->asInt() : nullptr;
    return number ? std::optional(static_cast<int>(*number)) : std::nullopt;
}

Result<Object> parseFile(std::string_view text, std::string_view format, int currentVersion,
                         const Migrations* migrations, int* savedVersion) {
    MUTT_TRY_ASSIGN(Value value, parse(text));
    Object* file = value.asObject();
    if (!file) {
        return Error(ErrorCode::InvalidData, std::format("the file must be an object, not {}", value.typeName()));
    }
    const Value* formatEntry = file->find("format");
    if (!formatEntry || !formatEntry->asString()) {
        return Error(ErrorCode::InvalidData, "the file has no \"format\"");
    }
    if (*formatEntry->asString() != format) {
        return Error(ErrorCode::InvalidData,
                     std::format("the file has the format \"{}\", not \"{}\"", *formatEntry->asString(), format));
    }
    const Value* versionEntry = file->find("version");
    if (!versionEntry || !versionEntry->asInt()) {
        return Error(ErrorCode::InvalidData, "the file has no whole number \"version\"");
    }
    const std::int64_t version = *versionEntry->asInt();
    if (version > currentVersion) {
        return Error(ErrorCode::UnsupportedVersion,
                     std::format("the file has version {}, but this engine supports up to version {}", version,
                                 currentVersion));
    }
    if (version < 0) {
        return Error(ErrorCode::InvalidData, "the \"version\" of the file is negative");
    }
    if (savedVersion) {
        *savedVersion = static_cast<int>(version);
    }
    if (version < currentVersion) {
        static const Migrations none;
        MUTT_TRY((migrations ? *migrations : none).run(value, format, static_cast<int>(version), currentVersion));
        file = value.asObject();
    }
    return std::move(*file);
}

}  // namespace mutt::collie
