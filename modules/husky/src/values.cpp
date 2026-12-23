#include <cmath>
#include <format>
#include <optional>
#include <string>
#include <type_traits>

#include "runtime.h"

// Vec2, Rect, and Color. They are never changed after they are made. See docs/specs/lua-api.md §2.

namespace mutt::husky {
namespace {

template <class T>
constexpr const char* typeName = nullptr;
template <>
constexpr const char* typeName<Vec2> = "Vec2";
template <>
constexpr const char* typeName<Rect> = "Rect";
template <>
constexpr const char* typeName<Color> = "Color";

template <class T>
void pushValue(lua_State* L, const T& value) {
    static_assert(std::is_trivially_copyable_v<T>);
    new (lua_newuserdatauv(L, sizeof(T), 0)) T(value);
    luaL_setmetatable(L, typeName<T>);
}
template <class T>
const T* testValue(lua_State* L, int index) {
    return static_cast<const T*>(luaL_testudata(L, index, typeName<T>));
}
template <class T>
const T& checkValue(lua_State* L, int index) {
    const T* value = testValue<T>(L, index);
    if (!value) {
        wrongArgument(L, index, ("a " + std::string(typeName<T>)).c_str());
    }
    return *value;
}

std::optional<float> field(const Vec2& v, std::string_view name) {
    return name == "x" ? std::optional(v.x) : name == "y" ? std::optional(v.y) : std::nullopt;
}
std::optional<float> field(const Rect& r, std::string_view name) {
    return name == "x"        ? std::optional(r.x)
           : name == "y"      ? std::optional(r.y)
           : name == "width"  ? std::optional(r.width)
           : name == "height" ? std::optional(r.height)
                              : std::nullopt;
}
std::optional<float> field(const Color& c, std::string_view name) {
    return name == "r"   ? std::optional(c.r)
           : name == "g" ? std::optional(c.g)
           : name == "b" ? std::optional(c.b)
           : name == "a" ? std::optional(c.a)
                         : std::nullopt;
}

template <class T>
int index(Runtime&, lua_State* L) {
    const T& value = checkValue<T>(L, 1);
    if (lua_type(L, 2) == LUA_TSTRING) {
        if (const auto number = field(value, lua_tostring(L, 2))) {
            lua_pushnumber(L, static_cast<lua_Number>(*number));
            return 1;
        }
        lua_pushvalue(L, 2);
        if (lua_rawget(L, lua_upvalueindex(1)) != LUA_TNIL) {
            return 1;
        }
    }
    throw ScriptError{std::format("{} has no field or method \"{}\"", typeName<T>, luaL_tolstring(L, 2, nullptr))};
}

template <class T>
int newIndex(Runtime&, lua_State* L) {
    const char* example = std::is_same_v<T, Vec2>   ? "self.transform.position = Vec2(5, y)"
                          : std::is_same_v<T, Rect> ? "sprite.region = Rect(0, 0, 16, 16)"
                                                    : "sprite.tint = Color(1, 0, 0)";
    throw ScriptError{std::format("cannot set \"{}\", because a {} cannot be changed in place. Assign a new one, such as {}",
                                  luaL_tolstring(L, 2, nullptr), typeName<T>, example)};
}

template <class T>
int equal(lua_State* L) {
    const T* a = testValue<T>(L, 1);
    const T* b = testValue<T>(L, 2);
    lua_pushboolean(L, a && b && *a == *b);
    return 1;
}

std::string text(float value) { return std::format("{}", value); }

int vec2ToString(Runtime&, lua_State* L) {
    const Vec2& v = checkValue<Vec2>(L, 1);
    lua_pushstring(L, std::format("Vec2({}, {})", text(v.x), text(v.y)).c_str());
    return 1;
}
int rectToString(Runtime&, lua_State* L) {
    const Rect& r = checkValue<Rect>(L, 1);
    lua_pushstring(L, std::format("Rect({}, {}, {}, {})", text(r.x), text(r.y), text(r.width), text(r.height)).c_str());
    return 1;
}
int colorToString(Runtime&, lua_State* L) {
    const Color& c = checkValue<Color>(L, 1);
    lua_pushstring(L, std::format("Color({}, {}, {}, {})", text(c.r), text(c.g), text(c.b), text(c.a)).c_str());
    return 1;
}

int add(Runtime&, lua_State* L) {
    pushVec2(L, checkValue<Vec2>(L, 1) + checkValue<Vec2>(L, 2));
    return 1;
}
int subtract(Runtime&, lua_State* L) {
    pushVec2(L, checkValue<Vec2>(L, 1) - checkValue<Vec2>(L, 2));
    return 1;
}
int multiply(Runtime&, lua_State* L) {
    if (const Vec2* v = testVec2(L, 1)) {
        pushVec2(L, *v * checkNumber(L, 2));
    } else {
        const float number = checkNumber(L, 1);
        pushVec2(L, checkValue<Vec2>(L, 2) * number);
    }
    return 1;
}
int divide(Runtime&, lua_State* L) {
    const Vec2& v = checkValue<Vec2>(L, 1);
    pushVec2(L, v / checkNumber(L, 2));
    return 1;
}
int negate(Runtime&, lua_State* L) {
    pushVec2(L, -checkValue<Vec2>(L, 1));
    return 1;
}

// The first argument of a constructor is the global itself.
int newVec2(Runtime&, lua_State* L) {
    pushVec2(L, {checkNumber(L, 2), checkNumber(L, 3)});
    return 1;
}
int newRect(Runtime&, lua_State* L) {
    pushRect(L, {checkNumber(L, 2), checkNumber(L, 3), checkNumber(L, 4), checkNumber(L, 5)});
    return 1;
}
int newColor(Runtime&, lua_State* L) {
    if (lua_type(L, 2) == LUA_TSTRING) {
        const auto color = Color::parse(lua_tostring(L, 2));
        if (!color) {
            throw ScriptError{std::format("\"{}\" is not a colour. Use \"#RRGGBB\" or \"#RRGGBBAA\"", lua_tostring(L, 2))};
        }
        pushColor(L, *color);
        return 1;
    }
    pushColor(L, {checkNumber(L, 2), checkNumber(L, 3), checkNumber(L, 4),
                  lua_isnoneornil(L, 5) ? 1.0f : checkNumber(L, 5)});
    return 1;
}

template <class T>
void addType(lua_State* L, lua_CFunction constructor, lua_CFunction toString) {
    luaL_newmetatable(L, typeName<T>);  // sets __name as well
    lua_newtable(L);
    addBuiltInFunctions(L, typeName<T>);
    lua_pushcclosure(L, Runtime::guarded<index<T>>, 1);
    lua_setfield(L, -2, "__index");
    const luaL_Reg functions[] = {{"__newindex", Runtime::guarded<newIndex<T>>},
                                  {"__eq", equal<T>},
                                  {"__tostring", toString},
                                  {nullptr, nullptr}};
    luaL_setfuncs(L, functions, 0);
    lua_pushboolean(L, false);
    lua_setfield(L, -2, "__metatable");
    lua_pop(L, 1);

    // The global is called to make a value.
    lua_newtable(L);
    if constexpr (std::is_same_v<T, Vec2>) {
        pushVec2(L, {});
        lua_setfield(L, -2, "zero");
    }
    makeReadOnly(L, typeName<T>);
    lua_getmetatable(L, -1);
    lua_pushcfunction(L, constructor);
    lua_setfield(L, -2, "__call");
    lua_pop(L, 1);
    lua_setglobal(L, typeName<T>);
}

}  // namespace

// Listed in bindings.cpp.
int vec2Length(Runtime&, lua_State* L) {
    lua_pushnumber(L, static_cast<lua_Number>(length(checkValue<Vec2>(L, 1))));
    return 1;
}
int vec2Normalized(Runtime&, lua_State* L) {
    pushVec2(L, normalized(checkValue<Vec2>(L, 1)));
    return 1;
}
int vec2Dot(Runtime&, lua_State* L) {
    lua_pushnumber(L, static_cast<lua_Number>(dot(checkValue<Vec2>(L, 1), checkValue<Vec2>(L, 2))));
    return 1;
}
int vec2Distance(Runtime&, lua_State* L) {
    lua_pushnumber(L, static_cast<lua_Number>(distance(checkValue<Vec2>(L, 1), checkValue<Vec2>(L, 2))));
    return 1;
}
int vec2Angle(Runtime&, lua_State* L) {
    const Vec2& v = checkValue<Vec2>(L, 1);
    lua_pushnumber(L, static_cast<lua_Number>(toDegrees(std::atan2(v.y, v.x))));
    return 1;
}
int vec2Rotated(Runtime&, lua_State* L) {
    pushVec2(L, rotated(checkValue<Vec2>(L, 1), toRadians(checkNumber(L, 2))));
    return 1;
}
int rectContains(Runtime&, lua_State* L) {
    lua_pushboolean(L, checkValue<Rect>(L, 1).contains(checkValue<Vec2>(L, 2)));
    return 1;
}

void pushVec2(lua_State* L, Vec2 value) { pushValue(L, value); }
void pushRect(lua_State* L, const Rect& value) { pushValue(L, value); }
void pushColor(lua_State* L, Color value) { pushValue(L, value); }
const Vec2* testVec2(lua_State* L, int index) { return testValue<Vec2>(L, index); }
const Rect* testRect(lua_State* L, int index) { return testValue<Rect>(L, index); }
const Color* testColor(lua_State* L, int index) { return testValue<Color>(L, index); }

void Runtime::addValueTypes(lua_State* L) {
    addType<Vec2>(L, guarded<newVec2>, guarded<vec2ToString>);
    luaL_getmetatable(L, typeName<Vec2>);
    const luaL_Reg operators[] = {{"__add", guarded<add>},      {"__sub", guarded<subtract>}, {"__mul", guarded<multiply>},
                                  {"__div", guarded<divide>},   {"__unm", guarded<negate>},   {nullptr, nullptr}};
    luaL_setfuncs(L, operators, 0);
    lua_pop(L, 1);
    addType<Rect>(L, guarded<newRect>, guarded<rectToString>);
    addType<Color>(L, guarded<newColor>, guarded<colorToString>);
}

}  // namespace mutt::husky
