#include "runtime.h"

#include <algorithm>
#include <format>

#include "mutt/beagle/log.h"
#include "mutt/husky/script_service.h"

namespace mutt::husky {
namespace {

// Weak table from the table of an instance to the handle of its component.
const char instancesKey = 0;

}  // namespace

ScriptService::ScriptService(corgi::World& world) : runtime_(std::make_unique<Runtime>(world)) {}

ScriptService::~ScriptService() {
    // Finalizers of scripts run when the state closes, and must not reach a world that is being destroyed.
    runtime_->closing_ = true;
}

Result<void> ScriptService::run(std::string_view code, std::string_view name) {
    const auto error = runtime_->attempt([&](lua_State* L) {
        if (luaL_loadbufferx(L, code.data(), code.size(), ("@" + std::string(name)).c_str(), "t") != LUA_OK) {
            lua_error(L);
        }
        lua_call(L, 0, 0);
    });
    return error ? Result<void>(Error(ErrorCode::InvalidArgument, *error)) : Result<void>();
}

Runtime::Runtime(corgi::World& world) : world_(world) {
    state_->L = luaL_newstate();
    MUTT_ASSERT_MSG(state_->L, "there is not enough memory for Lua");
    current_ = state_->L;
    *static_cast<Runtime**>(lua_getextraspace(current_)) = this;
    const auto error = attempt([&](lua_State* L) {
        lua_newtable(L);
        lua_newtable(L);
        lua_pushliteral(L, "k");
        lua_setfield(L, -2, "__mode");
        lua_setmetatable(L, -2);
        lua_rawsetp(L, LUA_REGISTRYINDEX, &instancesKey);
        openLibraries(L);
        addValueTypes(L);
        addBindings(L);
        protectGlobals(L);
    });
    MUTT_ASSERT_MSG(!error, "Lua could not be set up");
}

int Runtime::addTrace(lua_State* L) {
    const char* message = luaL_tolstring(L, 1, nullptr);
    luaL_traceback(L, L, message, 1);
    // The last entry is always the engine itself.
    std::string text = lua_tostring(L, -1);
    constexpr std::string_view engine = "\n\t[C]: in ?";
    if (text.ends_with(engine)) {
        text.resize(text.size() - engine.size());
    }
    if (text.ends_with("\nstack traceback:")) {
        text.resize(text.size() - std::string_view("\nstack traceback:").size());
    }
    lua_pushlstring(L, text.data(), text.size());
    return 1;
}

void Runtime::report(const std::string& error) {
    // An error that comes back every frame has the same message and is summarized.
    const std::string key = "script:" + error.substr(0, error.find("\nstack traceback:"));
    beagle::logger().writeRepeating(key, beagle::Severity::Error, "script", error);
}

// --- Files -------------------------------------------------------------------------------------------------------

void Runtime::pushFile(lua_State* L, const std::string& path) {
    File& file = files_[path];
    switch (file.state) {
        case File::State::Done: file.result.push(L); return;
        case File::State::Loading: throw ScriptError{std::format("{} requires itself, directly or through others", path)};
        case File::State::Failed: throw ScriptError{std::format("{} did not load", path)};
        case File::State::New: break;
    }
    struct Guard {
        File& file;
        explicit Guard(File& f) : file(f) { f.state = File::State::Loading; }
        ~Guard() {
            if (file.state == File::State::Loading) {
                file.state = File::State::Failed;
            }
        }
    } guard(file);
    file.asset = world_.assets().load<ScriptAsset>(path, "a script");
    if (!file.asset) {
        throw ScriptError{std::format("{} did not load", path)};
    }
    const std::string& source = file.asset->source;
    if (luaL_loadbufferx(L, source.data(), source.size(), ("@" + path).c_str(), "t") != LUA_OK) {
        lua_error(L);
    }
    lua_call(L, 0, 1);
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        lua_pushboolean(L, true);
    }
    lua_pushvalue(L, -1);
    file.result = keep(L);
    file.state = File::State::Done;
}

const ScriptClass* Runtime::classFor(const std::string& path) {
    const auto [it, isNew] = classes_.try_emplace(path);
    if (isNew) {
        auto type = std::make_unique<ScriptClass>();
        type->path = path;
        if (run([&](lua_State* L) { loadClass(L, *type); })) {
            // Other scripts may have been loaded in the meantime, but entries of a map stay where they are.
            it->second = std::move(type);
        }
    }
    return it->second.get();
}

void Runtime::readRequirements(lua_State* L, int table, ScriptClass& type) const {
    const int kind = lua_getfield(L, table, "requires");
    if (kind == LUA_TNIL) {
        return;
    }
    const int list = lua_gettop(L);
    if (kind != LUA_TTABLE) {
        throw ScriptError{std::format("{}: requires must be a list of component names", type.path)};
    }
    for (lua_Integer i = 1; lua_rawgeti(L, list, i) != LUA_TNIL; ++i, lua_pop(L, 1)) {
        const std::string name = lua_type(L, -1) == LUA_TSTRING ? lua_tostring(L, -1) : describe(L, -1);
        const collie::TypeInfo* component = world_.registry().findByName(name);
        if (!component || component->kind != collie::TypeKind::Component) {
            throw ScriptError{std::format("{}: requires: there is no component called \"{}\"", type.path, name)};
        }
        if (!component->create) {
            throw ScriptError{std::format("{}: requires: {} cannot be added itself. Name one of its variants", type.path,
                                          name)};
        }
        type.requirements.push_back({.type = component, .add = component});
    }
}

void Runtime::loadClass(lua_State* L, ScriptClass& type) {
    pushFile(L, type.path);
    const int table = lua_gettop(L);
    if (!lua_istable(L, table)) {
        throw ScriptError{std::format("{}: a script must return a table, but this one returned {}", type.path,
                                      describe(L, table))};
    }
    constexpr std::array readByEngine{std::string_view("executionOrder"), std::string_view("properties"),
                                      std::string_view("requires")};
    for (lua_pushnil(L); lua_next(L, table); lua_pop(L, 1)) {
        if (lua_type(L, -2) != LUA_TSTRING) {
            continue;
        }
        const std::string_view name = lua_tostring(L, -2);
        if (isReservedName(name) && std::ranges::find(callbackNames, name) == callbackNames.end() &&
            std::ranges::find(readByEngine, name) == readByEngine.end()) {
            throw ScriptError{std::format("{}: the name \"{}\" is reserved for the engine", type.path, name)};
        }
    }
    if (const int kind = lua_getfield(L, table, "executionOrder"); kind != LUA_TNIL) {
        if (kind != LUA_TNUMBER || !lua_isinteger(L, -1) || lua_tointeger(L, -1) != static_cast<int>(lua_tointeger(L, -1))) {
            throw ScriptError{std::format("{}: executionOrder must be a whole number", type.path)};
        }
        type.executionOrder = static_cast<int>(lua_tointeger(L, -1));
    }
    readRequirements(L, table, type);
    for (std::size_t i = 0; i < callbackNames.size(); ++i) {
        const int kind = lua_getfield(L, table, callbackNames[i]);
        if (kind == LUA_TNIL) {
            lua_pop(L, 1);
            continue;
        }
        if (kind != LUA_TFUNCTION) {
            throw ScriptError{std::format("{}: {} must be a function", type.path, callbackNames[i])};
        }
        type.functions[i] = keep(L);
        // Both list the callbacks in the same order.
        type.callbacks = type.callbacks | static_cast<corgi::Callbacks>(1u << i);
    }

    lua_newtable(L);
    lua_pushvalue(L, table);
    instanceMembers_.push(L);
    lua_pushcclosure(L, guarded<instanceIndex>, 2);
    lua_setfield(L, -2, "__index");
    instanceMembers_.push(L);
    lua_pushcclosure(L, guarded<instanceNewIndex>, 1);
    lua_setfield(L, -2, "__newindex");
    lua_pushboolean(L, false);
    lua_setfield(L, -2, "__metatable");
    type.metatable = keep(L);
}

// --- Instances ---------------------------------------------------------------------------------------------------

std::unique_ptr<Script::Instance> Runtime::instantiate(const Script& script) {
    // A missing file has been reported when it was loaded.
    const ScriptClass* type = script.script() ? classFor(script.script().path()) : nullptr;
    if (!type) {
        return nullptr;
    }
    auto instance = std::make_unique<Script::Instance>();
    instance->type = type;
    const bool ok = run([&](lua_State* L) {
        lua_newtable(L);
        type->metatable.push(L);
        lua_setmetatable(L, -2);
        lua_rawgetp(L, LUA_REGISTRYINDEX, &instancesKey);
        lua_pushvalue(L, -2);
        pushComponent(L, &script);
        lua_rawset(L, -3);
        lua_pop(L, 1);
        instance->table = keep(L);
    });
    return ok ? std::move(instance) : nullptr;
}

void Runtime::call(const Script::Instance& instance, Callback callback, std::optional<float> argument) {
    const LuaRef& function = instance.type->functions[static_cast<std::size_t>(callback)];
    run([&](lua_State* L) {
        function.push(L);
        instance.table.push(L);
        if (argument) {
            lua_pushnumber(L, static_cast<lua_Number>(*argument));
        }
        lua_call(L, argument ? 2 : 1, 0);
    });
}

void Runtime::pushInstance(lua_State* L, const Script& script) {
    if (const Script::Instance* instance = script.prepare()) {
        instance->table.push(L);
    } else {
        lua_pushnil(L);
    }
}

Script* Runtime::findScript(lua_State* L, int index) const {
    if (!lua_istable(L, index)) {
        return nullptr;
    }
    lua_pushvalue(L, index);
    lua_rawgetp(L, LUA_REGISTRYINDEX, &instancesKey);
    lua_insert(L, -2);
    lua_rawget(L, -2);
    const HandleData* handle = testHandle(L, -1);
    lua_pop(L, 2);
    if (!handle) {
        return nullptr;
    }
    corgi::Component* component = world_.find(Handle<corgi::Component>{handle->index, handle->generation});
    if (!component) {
        throw ScriptError{"the script no longer exists, because it or its object was destroyed"};
    }
    return static_cast<Script*>(component);
}

Script& Runtime::checkScript(lua_State* L, int index) const {
    Script* script = findScript(L, index);
    if (!script) {
        wrongArgument(L, index, "a script instance, such as self");
    }
    return *script;
}

void Runtime::collectGarbage() {
    run([](lua_State* L) { lua_gc(L, LUA_GCSTEP, 0); });
}

// --- Tools -------------------------------------------------------------------------------------------------------

std::string describe(lua_State* L, int index) {
    switch (lua_type(L, index)) {
        case LUA_TNONE:
        case LUA_TNIL: return "nothing";
        case LUA_TBOOLEAN: return "true or false";
        case LUA_TNUMBER: return "a number";
        case LUA_TSTRING: return "text";
        case LUA_TFUNCTION: return "a function";
        case LUA_TTABLE: return "a table";
        case LUA_TUSERDATA:
            if (luaL_getmetafield(L, index, "__name") == LUA_TSTRING) {
                const std::string name = lua_tostring(L, -1);
                lua_pop(L, 1);
                return "a " + name;
            }
            return "an engine value";
        default: return "a coroutine";
    }
}

void wrongArgument(lua_State* L, int index, const char* expected) {
    throw ScriptError{std::format("argument {}: expected {}, but got {}", index, expected, describe(L, index))};
}

std::string checkText(lua_State* L, int index) {
    if (lua_type(L, index) != LUA_TSTRING) {
        wrongArgument(L, index, "text");
    }
    std::size_t length = 0;
    const char* text = lua_tolstring(L, index, &length);
    return {text, length};
}

float checkNumber(lua_State* L, int index) {
    if (lua_type(L, index) != LUA_TNUMBER) {
        wrongArgument(L, index, "a number");
    }
    return static_cast<float>(lua_tonumber(L, index));
}

}  // namespace mutt::husky
