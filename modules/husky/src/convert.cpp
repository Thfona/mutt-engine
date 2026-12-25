#include <algorithm>
#include <format>

#include "mutt/beagle/profiler.h"
#include "mutt/collie/serialize.h"
#include "runtime.h"

// Between Var and Lua values. See docs/specs/lua-api.md §2.

namespace mutt::husky {

using collie::Kind;
using collie::PropertyType;
using collie::Var;

std::string placeOf(lua_State* L, const LuaRef& function) {
    if (!lua_checkstack(L, 1)) {
        return "a function";
    }
    lua_Debug info{};
    function.push(L);
    lua_getinfo(L, ">S", &info);
    const std::string_view source = info.source;
    return source.starts_with('@') ? std::format("{}:{}", source.substr(1), info.linedefined) : "a function";
}

void Runtime::push(lua_State* L, const Var& var) {
    luaL_checkstack(L, 6, "too many nested values");
    if (const auto* flag = var.get<bool>()) {
        lua_pushboolean(L, *flag);
    } else if (const auto* integer = var.get<std::int64_t>()) {
        lua_pushinteger(L, static_cast<lua_Integer>(*integer));
    } else if (const auto* number = var.get<double>()) {
        lua_pushnumber(L, *number);
    } else if (const auto* text = var.get<std::string>()) {
        lua_pushlstring(L, text->data(), text->size());
    } else if (const auto* vector = var.get<Vec2>()) {
        pushVec2(L, *vector);
    } else if (const auto* rect = var.get<Rect>()) {
        pushRect(L, *rect);
    } else if (const auto* color = var.get<Color>()) {
        pushColor(L, *color);
    } else if (const auto* object = var.get<collie::ObjectRef>()) {
        // An event can name an object that is already gone.
        pushHandle(L, {object->index, object->generation, false}, objectMetatable_);
    } else if (const auto* reference = var.get<collie::ComponentRef>()) {
        const corgi::Component* component =
            world_.find(Handle<corgi::Component>{reference->index, reference->generation});
        pushHandle(L, {reference->index, reference->generation, true},
                   metatableOf(L, component ? component->type() : nullptr));
    } else if (const auto* asset = var.get<collie::AssetPointer>(); asset && *asset) {
        lua_pushstring(L, (*asset)->path().c_str());
    } else if (const auto* list = var.get<collie::VarList>()) {
        lua_createtable(L, static_cast<int>(list->size()), 0);
        for (std::size_t i = 0; i < list->size(); ++i) {
            push(L, (*list)[i]);
            lua_rawseti(L, -2, static_cast<lua_Integer>(i) + 1);
        }
    } else if (const auto* fields = var.get<collie::VarStruct>()) {
        lua_createtable(L, 0, static_cast<int>(fields->fields.size()));
        for (const auto& [name, value] : fields->fields) {
            lua_pushlstring(L, name.data(), name.size());
            push(L, value);
            lua_rawset(L, -3);
        }
    } else if (const auto* shared = var.get<collie::SharedObject>(); shared && *shared) {
        pushShared(L, *shared);
    } else if (const auto* opaque = var.get<std::shared_ptr<collie::Opaque>>()) {
        const auto* value = dynamic_cast<const LuaValue*>(opaque->get());
        if (value) {
            value->push(L);
        } else {
            lua_pushnil(L);
        }
    } else {
        lua_pushnil(L);
    }
}

LuaCallback::LuaCallback(Runtime& runtime, LuaRef function, const Script* script)
    : runtime_(runtime), function_(std::move(function)) {
    if (script) {
        script_ = script->lifetime();
    }
}

void LuaCallback::call(collie::ComponentRef self, const collie::VarList& arguments) const {
    const Handle<corgi::Component> handle{self.index, self.generation};
    const auto* script = dynamic_cast<const Script*>(runtime_.world().find(handle));
    if (handle ? !script : script_ && script_->expired()) {
        return;
    }
    const Runtime::ScriptScope scope(runtime_, script);
    MUTT_PROFILE_SCOPE_AS(Script, placeOf(runtime_.currentState(), function_));
    runtime_.run([&](lua_State* L) {
        luaL_checkstack(L, static_cast<int>(arguments.size()) + 2, "too many arguments");
        function_.push(L);
        if (script) {
            Runtime::pushInstance(L, *script);
        }
        for (const Var& argument : arguments) {
            runtime_.push(L, argument);
        }
        lua_call(L, static_cast<int>(arguments.size()) + (script ? 1 : 0), 0);
    });
}

Var Runtime::read(lua_State* L, int index, const PropertyType& type) {
    index = lua_absindex(L, index);
    luaL_checkstack(L, 6, "too many nested values");
    const int actual = lua_type(L, index);
    const auto fail = [&]() -> Var {
        throw ScriptError{std::format("expected {}, but got {}", type.name(), describe(L, index))};
    };
    const bool isReference = type.kind == Kind::Object || type.kind == Kind::Component || type.kind == Kind::Asset;
    if ((actual == LUA_TNIL || actual == LUA_TNONE) && (type.optional || isReference || type.kind == Kind::Any)) {
        return {};
    }
    switch (type.kind) {
        case Kind::Bool: return actual == LUA_TBOOLEAN ? Var(lua_toboolean(L, index) != 0) : fail();
        case Kind::Int32:
        case Kind::Int64:
        case Kind::Float:
        case Kind::Double:
            if (actual != LUA_TNUMBER) {
                return fail();
            }
            return lua_isinteger(L, index) ? Var(static_cast<std::int64_t>(lua_tointeger(L, index)))
                                           : Var(static_cast<double>(lua_tonumber(L, index)));
        case Kind::Enum:
        case Kind::String: {
            if (actual != LUA_TSTRING) {
                return fail();
            }
            std::size_t length = 0;
            const char* text = lua_tolstring(L, index, &length);
            return std::string(text, length);
        }
        case Kind::Vec2: {
            const Vec2* value = testVec2(L, index);
            return value ? Var(*value) : fail();
        }
        case Kind::Rect: {
            const Rect* value = testRect(L, index);
            return value ? Var(*value) : fail();
        }
        case Kind::Color: {
            const Color* value = testColor(L, index);
            return value ? Var(*value) : fail();
        }
        case Kind::Object: {
            const HandleData* handle = testHandle(L, index);
            if (!handle || handle->component) {
                return fail();
            }
            checkObject(L, index);
            return collie::ObjectRef{handle->index, handle->generation};
        }
        case Kind::Component: {
            // Scripts pass themselves as self, which is a table.
            const Script* script = actual == LUA_TTABLE ? findScript(L, index) : nullptr;
            const HandleData* handle = testHandle(L, index);
            if (!script && (!handle || !handle->component)) {
                return fail();
            }
            const corgi::Component& component =
                script ? static_cast<const corgi::Component&>(*script) : checkComponent(L, index);
            if (type.type && !(component.type() && component.type()->isA(*type.type))) {
                return fail();
            }
            return collie::ComponentRef{component.handle().index, component.handle().generation};
        }
        case Kind::Callback: {
            if (actual != LUA_TFUNCTION) {
                return fail();
            }
            lua_pushvalue(L, index);
            return std::shared_ptr<collie::Opaque>(std::make_shared<LuaCallback>(*this, keep(L), script_));
        }
        case Kind::Asset: {
            if (actual != LUA_TSTRING) {
                throw ScriptError{std::format("expected the path of an asset of type {}, but got {}", type.assetType,
                                              describe(L, index))};
            }
            luaL_where(L, 1);
            const std::string requester = lua_tostring(L, -1);
            lua_pop(L, 1);
            // A problem is logged, and the reference then holds a placeholder.
            return collie::AssetPointer(world_.assets().loadUntyped({{}, lua_tostring(L, index)}, type.assetType,
                                                                    requester.empty() ? "a script" : requester));
        }
        case Kind::Shared: {
            const SharedData* shared = testShared(L, index);
            return shared && type.type && shared->type->isA(*type.type) ? Var(shared->object) : fail();
        }
        case Kind::Array: {
            if (actual != LUA_TTABLE) {
                return fail();
            }
            collie::VarList list;
            const auto count = static_cast<lua_Integer>(lua_rawlen(L, index));
            lua_Integer entries = 0;
            for (lua_pushnil(L); lua_next(L, index); lua_pop(L, 1)) {
                ++entries;
            }
            if (entries != count) {
                throw ScriptError{std::format("expected a {}, but got a table with other keys than 1, 2, 3, and so on",
                                              type.name())};
            }
            for (lua_Integer i = 1; i <= count; ++i) {
                lua_rawgeti(L, index, i);
                list.push_back(read(L, -1, *type.element));
                lua_pop(L, 1);
            }
            return list;
        }
        case Kind::Struct: {
            if (actual != LUA_TTABLE) {
                return fail();
            }
            collie::VarStruct fields;
            for (lua_pushnil(L); lua_next(L, index); lua_pop(L, 1)) {
                const std::string name = lua_type(L, -2) == LUA_TSTRING ? lua_tostring(L, -2) : describe(L, -2);
                const collie::Property* property = type.type->findProperty(name);
                if (!property) {
                    throw ScriptError{std::format("{} has no field \"{}\"", type.type->name, name)};
                }
                try {
                    fields.fields.emplace_back(name, read(L, -1, property->type));
                } catch (ScriptError& error) {
                    throw ScriptError{name + ": " + error.text};
                }
            }
            return fields;
        }
        case Kind::Any: {
            switch (actual) {
                case LUA_TBOOLEAN: return read(L, index, {.kind = Kind::Bool});
                case LUA_TNUMBER: return read(L, index, {.kind = Kind::Double});
                case LUA_TSTRING: return read(L, index, {.kind = Kind::String});
                default: break;
            }
            if (const HandleData* handle = testHandle(L, index)) {
                return handle->component ? Var(collie::ComponentRef{handle->index, handle->generation})
                                         : Var(collie::ObjectRef{handle->index, handle->generation});
            }
            if (const Vec2* vector = testVec2(L, index)) {
                return *vector;
            }
            if (const Rect* rect = testRect(L, index)) {
                return *rect;
            }
            if (const Color* color = testColor(L, index)) {
                return *color;
            }
            // Tables and functions stay what they are, so the receiver gets the same one.
            lua_pushvalue(L, index);
            return std::shared_ptr<collie::Opaque>(std::make_shared<LuaValue>(keep(L)));
        }
        case Kind::Plain: return read(L, index, {.kind = actual == LUA_TTABLE ? Kind::Data : Kind::Any});
        case Kind::Data: {
            if (actual != LUA_TTABLE) {
                return fail();
            }
            std::vector<const void*> tables;
            return readData(L, index, "", tables);
        }
        case Kind::Raw:
        case Kind::None: break;
    }
    throw ScriptError{std::format("scripts cannot set a value of type {}", type.name())};
}

namespace {

// The same as in a save. Much deeper ones would overflow the stack.
constexpr std::size_t maximumDepth = 100;

}  // namespace

Var Runtime::readData(lua_State* L, int index, const std::string& place, std::vector<const void*>& tables) {
    luaL_checkstack(L, 6, "too many nested tables");
    index = lua_absindex(L, index);
    const auto refuse = [&](const std::string& what) {
        throw ScriptError{place.empty() ? std::format("the table {}", what) : std::format("\"{}\" {}", place, what)};
    };
    if (tables.size() > maximumDepth) {
        // The whole place would be a very long text.
        const std::string start = place.substr(0, place.find_first_of(".["));
        throw ScriptError{std::format("{} has more than {} tables inside each other",
                                      start.empty() ? "the table" : "\"" + start + "\"", maximumDepth)};
    }
    if (lua_type(L, index) != LUA_TTABLE) {
        switch (lua_type(L, index)) {
            case LUA_TBOOLEAN:
            case LUA_TNUMBER:
            case LUA_TSTRING: return read(L, index, {.kind = Kind::Any});
            default: break;
        }
        if (testVec2(L, index) || testRect(L, index) || testColor(L, index)) {
            return read(L, index, {.kind = Kind::Any});
        }
        refuse(std::format("is {}, which is not plain data", describe(L, index)));
    }
    if (testInstance(L, index)) {
        refuse("is a script, which is not plain data");
    }
    const void* table = lua_topointer(L, index);
    if (std::ranges::find(tables, table) != tables.end()) {
        refuse("contains itself");
    }
    tables.push_back(table);
    const auto inner = [&](std::string_view key) { return place.empty() ? std::string(key) : std::format("{}.{}", place, key); };

    const auto count = static_cast<lua_Integer>(lua_rawlen(L, index));
    collie::VarStruct fields;
    lua_Integer entries = 0;
    for (lua_pushnil(L); lua_next(L, index); lua_pop(L, 1)) {
        ++entries;
        if (lua_type(L, -2) == LUA_TSTRING && count == 0) {
            std::size_t length = 0;
            const char* text = lua_tolstring(L, -2, &length);
            std::string key(text, length);
            Var value = readData(L, -1, inner(key), tables);
            fields.fields.emplace_back(std::move(key), std::move(value));
        } else if (count == 0 || !lua_isinteger(L, -2) || lua_tointeger(L, -2) < 1 || lua_tointeger(L, -2) > count) {
            lua_pushvalue(L, -2);
            const std::string key = luaL_tolstring(L, -1, nullptr);
            refuse(std::format("has the key {}. Keys must all be text, or 1, 2, 3, and so on", key));
        }
    }
    if (entries != 0 && count != 0 && entries != count) {
        refuse("has gaps. Keys must all be text, or 1, 2, 3, and so on");
    }
    Var result;
    if (count > 0) {
        collie::VarList list;
        for (lua_Integer i = 1; i <= count; ++i) {
            lua_rawgeti(L, index, i);
            list.push_back(readData(L, -1, std::format("{}[{}]", place, i), tables));
            lua_pop(L, 1);
        }
        result = std::move(list);
    } else {
        // The order of a table is different each time.
        std::ranges::sort(fields.fields, {}, [](const auto& field) -> const std::string& { return field.first; });
        result = std::move(fields);
    }
    tables.pop_back();
    return result;
}

collie::VarStruct Runtime::readEvent(lua_State* L, int index, const corgi::EventType& type) {
    if (lua_isnoneornil(L, index)) {
        return {};
    }
    if (!lua_istable(L, index)) {
        throw ScriptError{std::format("expected a table with the fields of the event, but got {}", describe(L, index))};
    }
    if (type.info) {
        const Var fields = read(L, index, {.kind = Kind::Struct, .type = type.info});
        return *fields.get<collie::VarStruct>();
    }
    index = lua_absindex(L, index);
    collie::VarStruct fields;
    for (lua_pushnil(L); lua_next(L, index); lua_pop(L, 1)) {
        const std::string name = lua_type(L, -2) == LUA_TSTRING ? lua_tostring(L, -2) : describe(L, -2);
        // The dispatcher checks the names.
        fields.fields.emplace_back(name, read(L, -1, {.kind = Kind::Any}));
    }
    return fields;
}

}  // namespace mutt::husky
