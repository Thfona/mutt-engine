#include <algorithm>
#include <cmath>
#include <format>
#include <new>

#include "mutt/husky/script_service.h"
#include "runtime.h"

// The properties that a script declares, and their values. See docs/specs/husky.md §6.1.

namespace mutt::husky {

using collie::Kind;
using collie::Property;
using collie::PropertyType;
using collie::Var;

namespace {

constexpr const char* declaredType = "property type";
// Weak table from the table of an instance to the values of its properties.
const char valuesKey = 0;

// Leaves a value on the stack that stands for a type without an obvious default.
int pushType(lua_State* L, PropertyType type) {
    new (lua_newuserdatauv(L, sizeof(PropertyType), 0)) PropertyType(std::move(type));
    luaL_setmetatable(L, declaredType);
    return 1;
}

int freeType(lua_State* L) {
    std::destroy_at(static_cast<PropertyType*>(lua_touserdata(L, 1)));
    return 0;
}

// The type of a default value. A list needs Property.array, because a table does not say what may be in it.
std::optional<PropertyType> typeOf(lua_State* L, int index) {
    switch (lua_type(L, index)) {
        case LUA_TBOOLEAN: return PropertyType{.kind = Kind::Bool};
        case LUA_TNUMBER: return PropertyType{.kind = Kind::Double};
        case LUA_TSTRING: return PropertyType{.kind = Kind::String};
        default: break;
    }
    if (const auto* declared = static_cast<const PropertyType*>(luaL_testudata(L, index, declaredType))) {
        return *declared;
    }
    if (testVec2(L, index)) {
        return PropertyType{.kind = Kind::Vec2};
    }
    if (testRect(L, index)) {
        return PropertyType{.kind = Kind::Rect};
    }
    if (testColor(L, index)) {
        return PropertyType{.kind = Kind::Color};
    }
    return std::nullopt;
}

bool isIdentifier(std::string_view name) {
    const auto isLetter = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; };
    return !name.empty() && isLetter(name.front()) &&
           std::ranges::all_of(name, [&](char c) { return isLetter(c) || (c >= '0' && c <= '9'); });
}

const Script& scriptOf(const void* object) {
    return static_cast<const Script&>(*static_cast<const collie::Reflected*>(object));
}

double numberOption(lua_State* L, int index, const std::string& where) {
    if (lua_type(L, index) != LUA_TNUMBER) {
        throw ScriptError{std::format("{} must be a number", where)};
    }
    return lua_tonumber(L, index);
}

std::string textOption(lua_State* L, int index, const std::string& where) {
    if (lua_type(L, index) != LUA_TSTRING) {
        throw ScriptError{std::format("{} must be text", where)};
    }
    return lua_tostring(L, index);
}

}  // namespace

// --- Declaring -----------------------------------------------------------------------------------------------------

int propertyObject(Runtime&, lua_State* L) { return pushType(L, {.kind = Kind::Object}); }

int propertyComponent(Runtime& runtime, lua_State* L) {
    const std::string name = checkText(L, 1);
    const collie::TypeInfo* type = runtime.world().registry().findByName(name);
    if (!type || type->kind != collie::TypeKind::Component) {
        throw ScriptError{std::format("there is no component called \"{}\"", name)};
    }
    return pushType(L, {.kind = Kind::Component, .type = type});
}

int propertyAsset(Runtime& runtime, lua_State* L) {
    const std::string name = checkText(L, 1);
    if (!runtime.world().assets().hasType(name)) {
        throw ScriptError{std::format("there is no type of asset called \"{}\"", name)};
    }
    return pushType(L, {.kind = Kind::Asset, .assetType = name});
}

int propertyArray(Runtime&, lua_State* L) {
    std::optional<PropertyType> element = typeOf(L, 1);
    if (!element) {
        wrongArgument(L, 1, "an example of an item, such as 0, Vec2.zero, or Property.object()");
    }
    return pushType(L, {.kind = Kind::Array, .element = std::make_shared<const PropertyType>(std::move(*element))});
}

void Runtime::addPropertyTypes(lua_State* L) {
    luaL_newmetatable(L, declaredType);
    lua_pushcfunction(L, freeType);
    lua_setfield(L, -2, "__gc");
    lua_pushboolean(L, false);
    lua_setfield(L, -2, "__metatable");
    lua_pop(L, 1);

    lua_newtable(L);
    lua_newtable(L);
    lua_pushliteral(L, "k");
    lua_setfield(L, -2, "__mode");
    lua_setmetatable(L, -2);
    lua_rawsetp(L, LUA_REGISTRYINDEX, &valuesKey);
}

void Runtime::readProperties(lua_State* L, int table, ScriptClass& type) {
    type.own.name = "Script";
    type.own.kind = collie::TypeKind::Component;
    const int kind = lua_getfield(L, table, "properties");
    if (kind == LUA_TNIL) {
        return;
    }
    const int list = lua_gettop(L);
    const std::string example = "{ \"speed\", 6 }";
    if (kind != LUA_TTABLE || (lua_rawlen(L, list) == 0 && (lua_pushnil(L), lua_next(L, list) != 0))) {
        throw ScriptError{std::format("{}: properties must be a list of entries such as {}", type.path, example)};
    }
    lua_settop(L, list);
    const auto count = static_cast<lua_Integer>(lua_rawlen(L, list));
    // Property objects are referred to by address, so the list must not grow later.
    type.own.properties.reserve(static_cast<std::size_t>(count));
    for (lua_Integer i = 1; i <= count; ++i) {
        lua_settop(L, list);
        lua_rawgeti(L, list, i);
        const int entry = lua_gettop(L);
        if (!lua_istable(L, entry)) {
            throw ScriptError{std::format("{}: property {} must be a table such as {}", type.path, i, example)};
        }
        if (lua_rawgeti(L, entry, 1) != LUA_TSTRING || !isIdentifier(lua_tostring(L, -1))) {
            throw ScriptError{std::format("{}: property {} must start with a name, such as in {}", type.path, i, example)};
        }
        Property property;
        property.name = lua_tostring(L, -1);
        const std::string where = std::format("{}: property \"{}\"", type.path, property.name);
        if (isReservedName(property.name)) {
            throw ScriptError{std::format("{}: this name is reserved for the engine", where)};
        }
        if (type.own.findProperty(property.name)) {
            throw ScriptError{std::format("{} is declared twice", where)};
        }
        lua_pushstring(L, property.name.c_str());
        if (lua_rawget(L, table) != LUA_TNIL) {
            throw ScriptError{std::format("{}: the script has something else with this name", where)};
        }
        lua_rawgeti(L, entry, 2);
        const int initial = lua_gettop(L);
        const std::optional<PropertyType> found = typeOf(L, initial);
        if (!found) {
            throw ScriptError{std::format("{} needs a default value. Property.object(), Property.component(type), "
                                          "Property.asset(type), and Property.array(item) declare the other types",
                                          where)};
        }
        property.type = *found;
        property.anyNumber = true;
        const bool hasValue = !luaL_testudata(L, initial, declaredType);

        for (lua_pushnil(L); lua_next(L, entry); lua_pop(L, 1)) {
            if (lua_isinteger(L, -2) && (lua_tointeger(L, -2) == 1 || lua_tointeger(L, -2) == 2)) {
                continue;
            }
            const std::string option = lua_type(L, -2) == LUA_TSTRING ? lua_tostring(L, -2) : describe(L, -2);
            const std::string place = where + ": " + option;
            const bool isNumber = found->kind == Kind::Double;
            if (option == "tooltip") {
                property.tooltip = textOption(L, -1, place);
            } else if (option == "label") {
                property.label = textOption(L, -1, place);
            } else if (option == "integer" && isNumber) {
                if (!lua_isboolean(L, -1)) {
                    throw ScriptError{place + " must be true or false"};
                }
                property.type.kind = lua_toboolean(L, -1) ? Kind::Int64 : Kind::Double;
            } else if ((option == "min" || option == "max") && (isNumber || found->kind == Kind::Vec2)) {
                (option == "min" ? property.min : property.max) = numberOption(L, -1, place);
            } else if (option == "step" && (isNumber || found->kind == Kind::Vec2 || found->kind == Kind::Rect)) {
                property.step = numberOption(L, -1, place);
            } else if (option == "choices" && found->kind == Kind::String) {
                if (!lua_istable(L, -1) || lua_rawlen(L, -1) == 0) {
                    throw ScriptError{place + " must be a list of texts"};
                }
                collie::TypeInfo& choices = type.choices.emplace_back();
                choices.kind = collie::TypeKind::Enum;
                for (lua_Integer j = 1; lua_rawgeti(L, -1, j) != LUA_TNIL; ++j, lua_pop(L, 1)) {
                    const std::string choice = textOption(L, -1, place + ": each choice");
                    choices.name += (j > 1 ? ", \"" : "one of \"") + choice + "\"";
                    choices.enumerators.emplace_back(choice, j - 1);
                }
                lua_pop(L, 1);
                property.type.kind = Kind::Enum;
                property.type.type = &choices;
            } else {
                throw ScriptError{std::format("{}: there is no option \"{}\" for a property of this type", where, option)};
            }
        }
        if (property.min && property.max && *property.min > *property.max) {
            throw ScriptError{std::format("{}: min is larger than max", where)};
        }
        if (hasValue) {
            const auto value = convert(property.type, read(L, initial, property.type));
            if (!value) {
                throw ScriptError{std::format("{}: the default: {}", where, value.error().text())};
            }
            property.defaultValue = *value;
        } else if (property.type.kind == Kind::Array) {
            property.defaultValue = collie::VarList();
        }
        const auto outside = [&](double number) {
            return (property.min && number < *property.min) || (property.max && number > *property.max);
        };
        const auto* real = property.defaultValue.get<double>();
        const auto* whole = property.defaultValue.get<std::int64_t>();
        const auto* vector = property.defaultValue.get<Vec2>();
        if ((real && outside(*real)) || (whole && outside(static_cast<double>(*whole))) ||
            (vector && (outside(static_cast<double>(vector->x)) || outside(static_cast<double>(vector->y))))) {
            throw ScriptError{std::format("{}: the default is not between min and max", where)};
        }
        if (property.label.empty()) {
            property.label = collie::labelFor(property.name);
        }
        property.get = [name = property.name](const void* object) { return scriptOf(object).value(name); };
        property.rawSet = [name = property.name](void* object, const Var& value) {
            return const_cast<Script&>(scriptOf(object)).setValue(name, value);
        };
        type.own.properties.push_back(std::move(property));
    }
    lua_settop(L, list - 1);

    lua_createtable(L, 0, static_cast<int>(count));
    for (Property& property : type.own.properties) {
        lua_pushlightuserdata(L, &property);
        lua_setfield(L, -2, property.name.c_str());
    }
    type.propertyTable = keep(L);
}

// --- Values --------------------------------------------------------------------------------------------------------

Result<Var> Runtime::convert(const PropertyType& type, Var value) const {
    const auto wrong = [&]() -> Result<Var> { return collie::wrongType(type.name(), value); };
    const bool isReference = type.kind == Kind::Object || type.kind == Kind::Component || type.kind == Kind::Asset;
    if (value.isNull()) {
        return isReference ? Result<Var>(Var()) : wrong();
    }
    switch (type.kind) {
        case Kind::Bool: return value.get<bool>() ? Result<Var>(value) : wrong();
        case Kind::Int64: {
            if (const auto* real = value.get<double>(); real && std::trunc(*real) == *real && std::abs(*real) < 9e15) {
                return Var(static_cast<std::int64_t>(*real));
            }
            return value.get<std::int64_t>() ? Result<Var>(value)
                                             : Result<Var>(collie::wrongType("a whole number", value));
        }
        case Kind::Double:
            if (const auto* whole = value.get<std::int64_t>()) {
                return Var(static_cast<double>(*whole));
            }
            return value.get<double>() ? Result<Var>(value) : wrong();
        case Kind::String: return value.get<std::string>() ? Result<Var>(value) : wrong();
        case Kind::Enum: {
            const auto* text = value.get<std::string>();
            if (!text) {
                return wrong();
            }
            for (const auto& [name, number] : type.type->enumerators) {
                if (name == *text) {
                    return value;
                }
            }
            return Error(ErrorCode::InvalidArgument, std::format("\"{}\" is not {}", *text, type.type->name));
        }
        case Kind::Vec2: return value.get<Vec2>() ? Result<Var>(value) : wrong();
        case Kind::Rect: return value.get<Rect>() ? Result<Var>(value) : wrong();
        case Kind::Color: return value.get<Color>() ? Result<Var>(value) : wrong();
        case Kind::Object: return value.get<collie::ObjectRef>() ? Result<Var>(value) : wrong();
        case Kind::Component: {
            const auto* reference = value.get<collie::ComponentRef>();
            if (!reference) {
                return wrong();
            }
            // One that is gone keeps its reference, as in C++.
            const auto* component = world_.find(Handle<corgi::Component>{reference->index, reference->generation});
            if (component && type.type && !(component->type() && component->type()->isA(*type.type))) {
                return Error(ErrorCode::InvalidArgument, std::format("expected a {}, but got a {}", type.type->name,
                                                                     component->typeName()));
            }
            return value;
        }
        case Kind::Asset: {
            const auto* pointer = value.get<collie::AssetPointer>();
            const auto slot = pointer ? std::dynamic_pointer_cast<labrador::AssetSlot>(*pointer) : nullptr;
            if (!slot) {
                return wrong();
            }
            if (slot->typeName() != type.assetType) {
                return Error(ErrorCode::InvalidArgument,
                             std::format("{} is an asset of type {}, but the type {} is needed", slot->path(),
                                         slot->typeName(), type.assetType));
            }
            return value;
        }
        case Kind::Array: {
            const auto* fields = value.get<collie::VarStruct>();
            if (fields && fields->fields.empty()) {
                return Var(collie::VarList());
            }
            auto* list = std::get_if<collie::VarList>(&value.data);
            if (!list) {
                return wrong();
            }
            for (std::size_t i = 0; i < list->size(); ++i) {
                auto item = convert(*type.element, std::move((*list)[i]));
                if (!item) {
                    return std::move(item).error().withContext(std::format("item {}", i + 1));
                }
                (*list)[i] = std::move(item).value();
            }
            return value;
        }
        default: return wrong();
    }
}

void Runtime::createValues(lua_State* L, const Script& script, const ScriptClass& type, int instance) {
    lua_rawgetp(L, LUA_REGISTRYINDEX, &valuesKey);
    lua_pushvalue(L, instance);
    lua_createtable(L, 0, static_cast<int>(type.own.properties.size()));
    for (const Property& property : type.own.properties) {
        push(L, script.storedValue(property));
        lua_setfield(L, -2, property.name.c_str());
    }
    lua_rawset(L, -3);
    lua_pop(L, 1);
}

void Runtime::pushValues(lua_State* L, int instance) {
    instance = lua_absindex(L, instance);
    lua_rawgetp(L, LUA_REGISTRYINDEX, &valuesKey);
    lua_pushvalue(L, instance);
    lua_rawget(L, -2);
    lua_remove(L, -2);
}

void Runtime::setInstanceValue(const Script::Instance& instance, const std::string& name, const Var& value) {
    run([&](lua_State* L) {
        instance.table.push(L);
        pushValues(L, -1);
        push(L, value);
        lua_setfield(L, -2, name.c_str());
    });
}

std::optional<Var> Runtime::instanceValue(const Script::Instance& instance, const Property& property) {
    std::optional<Var> result;
    // A script can have put anything into one of its lists.
    static_cast<void>(attempt([&](lua_State* L) {
        instance.table.push(L);
        pushValues(L, -1);
        lua_getfield(L, -1, property.name.c_str());
        if (auto value = convert(property.type, read(L, -1, property.type))) {
            result = std::move(value).value();
        }
    }));
    return result;
}

const Property* Runtime::findProperty(lua_State* L, int properties) {
    if (!lua_istable(L, properties)) {
        return nullptr;
    }
    lua_pushvalue(L, 2);
    const bool found = lua_rawget(L, properties) == LUA_TLIGHTUSERDATA;
    const auto* property = found ? static_cast<const Property*>(lua_touserdata(L, -1)) : nullptr;
    lua_pop(L, 1);
    return property;
}

// --- Script --------------------------------------------------------------------------------------------------------

const collie::TypeInfo* Script::ownProperties() const {
    static const collie::TypeInfo none{.name = "Script", .kind = collie::TypeKind::Component};
    const ScriptClass* type = scriptClass();
    return type ? &type->own : &none;
}

Var Script::storedValue(const Property& property) const {
    const auto it = values_.find(property.name);
    if (it == values_.end()) {
        return property.defaultValue;
    }
    // The script may have changed since the value was set.
    auto value = world().service<ScriptService>()->runtime().convert(property.type, it->second);
    return value ? std::move(value).value() : property.defaultValue;
}

Var Script::value(const std::string& name) const {
    const ScriptClass* type = scriptClass();
    const Property* property = type ? type->own.findProperty(name) : nullptr;
    if (!property) {
        return {};
    }
    // Scripts can change a list without assigning it.
    if (instance_ && property->type.kind == Kind::Array) {
        if (auto live = world().service<ScriptService>()->runtime().instanceValue(*instance_, *property)) {
            return *std::move(live);
        }
    }
    return storedValue(*property);
}

Result<void> Script::setValue(const std::string& name, const Var& given) {
    const ScriptClass* type = scriptClass();
    const Property* property = type ? type->own.findProperty(name) : nullptr;
    if (!property) {
        return Error(ErrorCode::NotFound, std::format("the script has no property \"{}\"", name));
    }
    Runtime& runtime = world().service<ScriptService>()->runtime();
    MUTT_TRY_ASSIGN(Var value, runtime.convert(property->type, given));
    if (instance_) {
        runtime.setInstanceValue(*instance_, name, value);
    }
    // Values that equal the default are not kept, so that they follow the script if it changes the default.
    if (value == property->defaultValue) {
        values_.erase(name);
    } else {
        values_.insert_or_assign(name, std::move(value));
    }
    return {};
}

void Script::keepLiveValues() {
    const ScriptClass* type = scriptClass();
    if (!type || !instance_) {
        return;
    }
    for (const Property& property : type->own.properties) {
        if (property.type.kind == Kind::Array) {
            Var live = value(property.name);
            if (live == property.defaultValue) {
                values_.erase(property.name);
            } else {
                values_.insert_or_assign(property.name, std::move(live));
            }
        }
    }
}

}  // namespace mutt::husky
