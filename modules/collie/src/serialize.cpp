#include "mutt/collie/serialize.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <set>
#include <utility>

#include "mutt/beagle/log.h"

namespace mutt::collie {
namespace {

Error wrongValue(std::string_view expected, const Value& actual) {
    return Error(ErrorCode::InvalidData, std::format("expected {}, but found {}", expected, actual.typeName()));
}

Result<std::vector<float>> readNumbers(const Value& value, std::size_t count) {
    const Array* array = value.asArray();
    if (!array || array->size() != count || !std::ranges::all_of(*array, &Value::isNumber)) {
        return Error(ErrorCode::InvalidData, std::format("expected a list of {} numbers", count));
    }
    std::vector<float> numbers;
    for (const Value& item : *array) {
        numbers.push_back(static_cast<float>(item.number()));
    }
    return numbers;
}

Result<Id64> readId(const Value& value) {
    const std::string* text = value.asString();
    const auto id = text ? Id64::parse(*text) : std::nullopt;
    if (!id) {
        return Error(ErrorCode::InvalidData, "an object reference needs an ID of 16 lowercase hex digits");
    }
    return *id;
}

// References that cannot be resolved become empty.
Result<Var> orEmpty(Result<Var> result) {
    if (!result) {
        MUTT_LOG_ERROR("collie", "a reference is left empty: {}", result.error().text());
        return Var();
    }
    return result;
}

}  // namespace

Value writeReference(const FileReference& reference) {
    Object object;
    if (reference.path.size() == 1) {
        object.set("$object", reference.path.front().toString());
    } else {
        Array path;
        for (Id64 id : reference.path) {
            path.emplace_back(id.toString());
        }
        object.set("$object", std::move(path));
    }
    if (reference.component) {
        object.set("component", reference.component->toString());
    }
    return object;
}

Result<FileReference> readReference(const Value& value) {
    const Object* object = value.asObject();
    const Value* target = object ? object->find("$object") : nullptr;
    if (!target) {
        return wrongValue("a reference such as {\"$object\": \"<id>\"}", value);
    }
    FileReference reference;
    if (const Array* path = target->asArray()) {
        for (const Value& item : *path) {
            MUTT_TRY_ASSIGN(const Id64 id, readId(item));
            reference.path.push_back(id);
        }
    } else {
        MUTT_TRY_ASSIGN(const Id64 id, readId(*target));
        reference.path.push_back(id);
    }
    if (reference.path.empty()) {
        return Error(ErrorCode::InvalidData, "an object reference has no ID");
    }
    if (const Value* component = object->find("component")) {
        MUTT_TRY_ASSIGN(const Id64 id, readId(*component));
        reference.component = id;
    }
    return reference;
}

Result<AssetReference> readAssetReference(const Value& value) {
    const Object* object = value.asObject();
    if (!object) {
        return wrongValue("an asset reference such as {\"path\": \"res://hero.png\"}", value);
    }
    AssetReference reference;
    if (const Value* id = object->find("$asset")) {
        const std::string* text = id->asString();
        const auto parsed = text ? Id128::parse(*text) : std::nullopt;
        if (!parsed) {
            return Error(ErrorCode::InvalidData, "an asset reference needs an ID of 32 lowercase hex digits");
        }
        reference.id = *parsed;
    }
    if (const Value* path = object->find("path")) {
        if (!path->asString()) {
            return wrongValue("a path", *path);
        }
        reference.path = *path->asString();
    }
    if (!reference.id && reference.path.empty()) {
        return Error(ErrorCode::InvalidData, "an asset reference needs \"$asset\" or \"path\"");
    }
    return reference;
}

std::vector<AssetReference> findAssetReferences(const Object& value) {
    std::vector<AssetReference> found;
    std::set<std::pair<std::string, std::string>> seen;
    const auto search = [&](const auto& self, const Value& item) -> void {
        if (const Array* array = item.asArray()) {
            for (const Value& child : *array) {
                self(self, child);
            }
        } else if (const Object* object = item.asObject()) {
            if (object->contains("$asset")) {
                if (auto reference = readAssetReference(item);
                    reference && seen.emplace(reference->id.toString(), reference->path).second) {
                    found.push_back(std::move(reference).value());
                }
                return;
            }
            // References that were written by hand may have only a path.
            const Value* path = object->find("path");
            if (path && object->size() == 1 && path->asString() && path->asString()->find("://") != std::string::npos &&
                seen.emplace("", *path->asString()).second) {
                found.push_back({{}, *path->asString()});
                return;
            }
            for (const auto& [name, child] : *object) {
                self(self, child);
            }
        }
    };
    for (const auto& [name, child] : value) {
        search(search, child);
    }
    return found;
}

Result<Value> toValue(const PropertyType& type, const Var& var, const ReferenceWriter* references) {
    if (var.isNull()) {
        return Value();
    }
    switch (type.kind) {
        case Kind::Bool:
            if (const auto* value = var.get<bool>()) {
                return Value(*value);
            }
            break;
        case Kind::Int32:
        case Kind::Int64:
            if (const auto* value = var.get<std::int64_t>()) {
                return Value(*value);
            }
            break;
        case Kind::Float:
        case Kind::Double:
            if (const auto* value = var.get<double>()) {
                if (!std::isfinite(*value)) {
                    return Error(ErrorCode::InvalidData, "the value is infinite or not a number, which cannot be saved");
                }
                return type.kind == Kind::Float ? Value(static_cast<float>(*value)) : Value(*value);
            }
            break;
        case Kind::String:
        case Kind::Enum:
            if (const auto* value = var.get<std::string>()) {
                return Value(*value);
            }
            break;
        case Kind::Vec2:
            if (const auto* value = var.get<Vec2>()) {
                return Value(Array{value->x, value->y});
            }
            break;
        case Kind::Rect:
            if (const auto* value = var.get<Rect>()) {
                return Value(Array{value->x, value->y, value->width, value->height});
            }
            break;
        case Kind::Color:
            if (const auto* value = var.get<Color>()) {
                return Value(value->toString());
            }
            break;
        case Kind::Struct:
            if (const auto* value = var.get<VarStruct>()) {
                Object object;
                for (const Property& property : type.type->properties) {
                    const Var* field = value->find(property.name);
                    if (field && *field != property.defaultValue) {
                        MUTT_TRY_ASSIGN(Value written, toValue(property.type, *field, references));
                        object.set(property.name, std::move(written));
                    }
                }
                return Value(std::move(object));
            }
            break;
        case Kind::Object:
            if (const auto* value = var.get<ObjectRef>()) {
                const auto reference = references ? references->object(*value) : std::nullopt;
                return reference ? writeReference(*reference) : Value();
            }
            break;
        case Kind::Component:
            if (const auto* value = var.get<ComponentRef>()) {
                const auto reference = references ? references->component(*value) : std::nullopt;
                return reference ? writeReference(*reference) : Value();
            }
            break;
        case Kind::Asset:
            if (const auto* value = var.get<AssetPointer>()) {
                if (!*value) {
                    return Value();
                }
                Object object;
                if ((*value)->id()) {
                    object.set("$asset", (*value)->id().toString());
                }
                object.set("path", (*value)->path());
                return Value(std::move(object));
            }
            break;
        case Kind::Array:
            if (const auto* list = var.get<VarList>()) {
                Array array;
                for (const Var& item : *list) {
                    MUTT_TRY_ASSIGN(Value written, toValue(*type.element, item, references));
                    array.push_back(std::move(written));
                }
                return Value(std::move(array));
            }
            break;
        case Kind::Raw:
            if (const auto* value = var.get<std::shared_ptr<const Value>>()) {
                return *value ? **value : Value();
            }
            break;
        case Kind::None:
        case Kind::Shared:
        case Kind::Callback:
        case Kind::Data:
        case Kind::Plain:
        case Kind::Any: return Error(ErrorCode::InvalidArgument, "the value has a type that cannot be saved");
    }
    return wrongType(type.name(), var);
}

Result<Var> fromValue(const PropertyType& type, const Value& value, ReferenceReader* references) {
    const bool isReference = type.kind == Kind::Object || type.kind == Kind::Component || type.kind == Kind::Asset;
    if (value.isNull() && (type.optional || isReference || type.kind == Kind::Raw)) {
        return Var();
    }
    if (isReference && !references) {
        return Error(ErrorCode::InvalidData, "references are not allowed here");
    }
    switch (type.kind) {
        case Kind::Bool:
            if (const bool* item = value.asBool()) {
                return Var(*item);
            }
            return wrongValue("true or false", value);
        case Kind::Int32:
        case Kind::Int64:
            if (const std::int64_t* item = value.asInt()) {
                return Var(*item);
            }
            return value.isNumber() ? Var(value.number()) : Result<Var>(wrongValue("a whole number", value));
        case Kind::Float:
        case Kind::Double:
            if (value.isNumber()) {
                return Var(value.number());
            }
            return wrongValue("a number", value);
        case Kind::String:
        case Kind::Enum:
            if (const std::string* text = value.asString()) {
                return Var(*text);
            }
            return wrongValue("text", value);
        case Kind::Vec2: {
            MUTT_TRY_ASSIGN(const auto n, readNumbers(value, 2));
            return Var(Vec2{n[0], n[1]});
        }
        case Kind::Rect: {
            MUTT_TRY_ASSIGN(const auto n, readNumbers(value, 4));
            return Var(Rect{n[0], n[1], n[2], n[3]});
        }
        case Kind::Color: {
            const std::string* text = value.asString();
            const auto color = text ? Color::parse(*text) : std::nullopt;
            return color ? Var(*color)
                         : Result<Var>(Error(ErrorCode::InvalidData, "expected a color such as \"#RRGGBBAA\""));
        }
        case Kind::Struct: {
            const Object* object = value.asObject();
            if (!object) {
                return wrongValue("an object", value);
            }
            VarStruct fields;
            for (const auto& [name, item] : *object) {
                const Property* property = type.type->findProperty(name);
                if (!property) {
                    return Error(ErrorCode::InvalidData, std::format("{} has no field \"{}\"", type.type->name, name));
                }
                auto field = fromValue(property->type, item, references);
                if (!field) {
                    return std::move(field).error().withContext(name);
                }
                fields.fields.emplace_back(name, std::move(field).value());
            }
            return Var(std::move(fields));
        }
        case Kind::Object: {
            MUTT_TRY_ASSIGN(const FileReference reference, readReference(value));
            return orEmpty(references->object(reference));
        }
        case Kind::Component: {
            MUTT_TRY_ASSIGN(const FileReference reference, readReference(value));
            return orEmpty(references->component(reference));
        }
        case Kind::Asset: {
            MUTT_TRY_ASSIGN(const AssetReference reference, readAssetReference(value));
            return orEmpty(references->asset(reference, type.assetType));
        }
        case Kind::Array: {
            const Array* array = value.asArray();
            if (!array) {
                return wrongValue("a list", value);
            }
            VarList list;
            for (std::size_t i = 0; i < array->size(); ++i) {
                auto item = fromValue(*type.element, (*array)[i], references);
                if (!item) {
                    return std::move(item).error().withContext(std::format("item {}", i + 1));
                }
                list.push_back(std::move(item).value());
            }
            return Var(std::move(list));
        }
        case Kind::Raw: return Var(std::make_shared<const Value>(value));
        case Kind::None:
        case Kind::Shared:
        case Kind::Callback:
        case Kind::Data:
        case Kind::Plain:
        case Kind::Any: break;
    }
    return Error(ErrorCode::InvalidData, "the property has a type that cannot be saved");
}

Result<Object> writeProperties(const TypeInfo& type, const void* object, const ReferenceWriter* references) {
    Object result;
    for (const Property& property : type.properties) {
        if (property.readOnly || property.transient) {
            continue;
        }
        const Var current = property.get(object);
        if (current == property.defaultValue) {
            continue;
        }
        auto value = toValue(property.type, current, references);
        if (!value) {
            return std::move(value).error().withContext(type.name + "." + property.name);
        }
        result.set(property.name, std::move(value).value());
    }
    return result;
}

Result<void> readProperties(const TypeInfo& type, void* object, const Object& values, ReferenceReader* references,
                            std::string_view where, Object* unknown) {
    for (const auto& [name, value] : values) {
        const Property* property = type.findProperty(name);
        if (!property) {
            const auto renamed = std::ranges::find_if(type.properties, [&](const Property& candidate) {
                return std::ranges::find(candidate.renamedFrom, name) != candidate.renamedFrom.end();
            });
            property = renamed != type.properties.end() ? &*renamed : nullptr;
        }
        if (!property || property->readOnly) {
            MUTT_LOG_WARN("collie", "{}: {} \"{}\" is ignored", where, property ? "read-only property" : "unknown property",
                          name);
            if (unknown) {
                unknown->set(name, value);
            }
            continue;
        }
        auto var = fromValue(property->type, value, references);
        if (!var) {
            return std::move(var).error().withContext(std::format("{}: {}", where, name));
        }
        if (auto result = property->set(object, std::move(var).value()); !result) {
            return std::move(result).error().withContext(std::format("{}: {}", where, name));
        }
    }
    return {};
}

}  // namespace mutt::collie
