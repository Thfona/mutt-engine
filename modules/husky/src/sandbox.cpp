#include <algorithm>
#include <format>

#include "mutt/beagle/log.h"
#include "runtime.h"

// What scripts can and cannot use of Lua itself. See docs/specs/husky.md §4.

namespace mutt::husky {
namespace {

// Marks the metatables made by makeReadOnly.
const char readOnlyKey = 0;

int refuseChange(Runtime&, lua_State* L) {
    const std::string name = lua_type(L, 2) == LUA_TSTRING ? lua_tostring(L, 2) : describe(L, 2);
    if (lua_isnil(L, lua_upvalueindex(1))) {
        throw ScriptError{std::format("cannot assign to the global variable \"{}\". Use a local variable instead", name)};
    }
    throw ScriptError{std::format("cannot change \"{}\" of {}, because it is shared", name,
                                  lua_tostring(L, lua_upvalueindex(1)))};
}

// Upvalue: the content.
int readOnlyNext(lua_State* L) {
    lua_settop(L, 2);
    return lua_next(L, lua_upvalueindex(1)) != 0 ? 2 : (lua_pushnil(L), 1);
}

// Scripts must not get the content itself, because they could change it. Upvalue: the function above.
int readOnlyPairs(lua_State* L) {
    lua_pushvalue(L, lua_upvalueindex(1));
    lua_pushvalue(L, 1);
    lua_pushnil(L);
    return 3;
}

int safeRawset(Runtime&, lua_State* L) {
    if (!lua_istable(L, 1)) {
        wrongArgument(L, 1, "a table");
    }
    if (lua_getmetatable(L, 1)) {
        if (lua_rawgetp(L, -1, &readOnlyKey) != LUA_TNIL) {
            throw ScriptError{"this table is shared and cannot be changed"};
        }
    }
    lua_settop(L, 3);
    // The names of the engine are protected on instances as well.
    if (Runtime::of(L).findScript(L, 1) && lua_type(L, 2) == LUA_TSTRING && isReservedName(lua_tostring(L, 2))) {
        throw ScriptError{std::format("the name \"{}\" is reserved for the engine", lua_tostring(L, 2))};
    }
    // A field with the name of a property would hide it.
    if (const Script* script = Runtime::of(L).findScript(L, 1);
        script && lua_type(L, 2) == LUA_TSTRING && script->ownProperties()->findProperty(lua_tostring(L, 2))) {
        throw ScriptError{std::format("\"{}\" is a property. Assign it without rawset", lua_tostring(L, 2))};
    }
    lua_rawset(L, 1);
    return 1;
}

// Forces text mode, because precompiled code can crash Lua.
int safeLoad(lua_State* L) {
    if (lua_gettop(L) < 3) {
        lua_settop(L, 3);
    }
    lua_pushliteral(L, "t");
    lua_replace(L, 3);
    lua_pushvalue(L, lua_upvalueindex(1));
    lua_insert(L, 1);
    lua_call(L, lua_gettop(L) - 1, LUA_MULTRET);
    return lua_gettop(L);
}

int require(Runtime& runtime, lua_State* L) {
    std::string name = checkText(L, 1);
    const std::string invalid = std::format("\"{}\" is not the name of a script. \"scripts.player\" means "
                                            "res://scripts/player.lua", name);
    if (name.empty() || name.find_first_of("/\\:") != std::string::npos) {
        throw ScriptError{invalid};
    }
    std::ranges::replace(name, '.', '/');
    runtime.pushFile(L, "res://" + name + ".lua");
    return 1;
}

void writeLog(lua_State* L, beagle::Severity severity, const std::string& text) {
    luaL_where(L, 1);
    beagle::logger().write(severity, "script", lua_tostring(L, -1) + text);
    lua_pop(L, 1);
}

int print(Runtime&, lua_State* L) {
    std::string text;
    const int count = lua_gettop(L);
    for (int i = 1; i <= count; ++i) {
        std::size_t length = 0;
        const char* part = luaL_tolstring(L, i, &length);
        text += i > 1 ? "\t" : "";
        text.append(part, length);
        lua_pop(L, 1);
    }
    writeLog(L, beagle::Severity::Info, text);
    return 0;
}

}  // namespace

void makeReadOnly(lua_State* L, const char* name) {
    const int content = lua_gettop(L);
    lua_newtable(L);
    lua_newtable(L);
    lua_pushvalue(L, content);
    lua_setfield(L, -2, "__index");
    if (name) {
        lua_pushstring(L, name);
    } else {
        lua_pushnil(L);
    }
    lua_pushcclosure(L, Runtime::guarded<refuseChange>, 1);
    lua_setfield(L, -2, "__newindex");
    lua_pushvalue(L, content);
    lua_pushcclosure(L, readOnlyNext, 1);
    lua_pushcclosure(L, readOnlyPairs, 1);
    lua_setfield(L, -2, "__pairs");
    lua_pushboolean(L, false);
    lua_setfield(L, -2, "__metatable");
    lua_pushboolean(L, true);
    lua_rawsetp(L, -2, &readOnlyKey);
    lua_setmetatable(L, -2);
    lua_remove(L, content);
}

void Runtime::openLibraries(lua_State* L) {
    const luaL_Reg libraries[] = {{LUA_GNAME, luaopen_base},           {LUA_STRLIBNAME, luaopen_string},
                                  {LUA_TABLIBNAME, luaopen_table},     {LUA_MATHLIBNAME, luaopen_math},
                                  {LUA_UTF8LIBNAME, luaopen_utf8},     {LUA_COLIBNAME, luaopen_coroutine},
                                  {LUA_OSLIBNAME, luaopen_os}};
    for (const luaL_Reg& library : libraries) {
        luaL_requiref(L, library.name, library.func, true);
        lua_pop(L, 1);
    }

    for (const char* name : {"dofile", "loadfile", "collectgarbage", "warn"}) {
        lua_pushnil(L);
        lua_setglobal(L, name);
    }
    lua_getglobal(L, "load");
    lua_pushcclosure(L, safeLoad, 1);
    lua_setglobal(L, "load");
    lua_pushcfunction(L, guarded<safeRawset>);
    lua_setglobal(L, "rawset");
    lua_pushcfunction(L, guarded<require>);
    lua_setglobal(L, "require");
    lua_pushcfunction(L, guarded<print>);
    lua_setglobal(L, "print");

    // Only the harmless functions of os.
    lua_getglobal(L, LUA_OSLIBNAME);
    lua_newtable(L);
    for (const char* name : {"time", "clock", "date"}) {
        lua_getfield(L, -2, name);
        lua_setfield(L, -2, name);
    }
    lua_setglobal(L, LUA_OSLIBNAME);
    lua_pop(L, 1);

    lua_getglobal(L, LUA_STRLIBNAME);
    lua_pushnil(L);
    lua_setfield(L, -2, "dump");
    lua_pop(L, 1);
    // Text values share a metatable, which leads to the string library.
    lua_pushliteral(L, "");
    lua_getmetatable(L, -1);
    lua_pushboolean(L, false);
    lua_setfield(L, -2, "__metatable");
    lua_pop(L, 2);

    for (const char* name :
         {LUA_STRLIBNAME, LUA_TABLIBNAME, LUA_MATHLIBNAME, LUA_UTF8LIBNAME, LUA_COLIBNAME, LUA_OSLIBNAME}) {
        lua_getglobal(L, name);
        makeReadOnly(L, name);
        lua_setglobal(L, name);
    }
}

void Runtime::protectGlobals(lua_State* L) {
    lua_pushglobaltable(L);
    lua_pushvalue(L, -1);
    makeReadOnly(L, nullptr);
    lua_pushvalue(L, -1);
    lua_setfield(L, -3, LUA_GNAME);
    // Code that is loaded from here on sees the protected table.
    lua_rawseti(L, LUA_REGISTRYINDEX, LUA_RIDX_GLOBALS);
    lua_pop(L, 1);
}

}  // namespace mutt::husky
