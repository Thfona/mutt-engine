#include <algorithm>
#include <format>
#include <new>
#include <typeinfo>

#include "mutt/beagle/log.h"
#include "mutt/beagle/profiler.h"
#include "mutt/corgi/events.h"
#include "mutt/husky/reference.h"
#include "runtime.h"
#include "tasks.h"

// Objects, components, services, and events. See docs/specs/lua-api.md §3 to §5.

namespace mutt::husky {

int vec2Length(Runtime&, lua_State* L);
int vec2Normalized(Runtime&, lua_State* L);
int vec2Dot(Runtime&, lua_State* L);
int vec2Distance(Runtime&, lua_State* L);
int vec2Angle(Runtime&, lua_State* L);
int vec2Rotated(Runtime&, lua_State* L);
int rectContains(Runtime&, lua_State* L);

namespace {

using collie::Reflected;
using collie::TypeInfo;
using collie::TypeKind;
using corgi::Component;
using corgi::GameObject;

const char handleKey = 0;             // marks the metatables of handles
const char objectHandlesKey = 0;      // weak tables with the handles in use
const char componentHandlesKey = 0;
const char sharedKey = 0;             // marks the metatables of shared objects
constexpr const char* subscriptionType = "Subscription";

// Results of Collie and Corgi become Lua errors.
template <class T>
T orThrow(Result<T> result) {
    if (!result) {
        throw ScriptError{result.error().text()};
    }
    if constexpr (!std::is_void_v<T>) {
        return std::move(result).value();
    }
}

const TypeInfo& checkComponentType(Runtime& runtime, lua_State* L, int index) {
    const std::string name = checkText(L, index);
    const TypeInfo* type = runtime.world().registry().findByName(name);
    if (!type || type->kind != TypeKind::Component) {
        throw ScriptError{std::format("there is no component called \"{}\"", name)};
    }
    return *type;
}

std::string checkScriptPath(lua_State* L, int index) {
    std::string path = checkText(L, index);
    if (!path.starts_with("res://") || !path.ends_with(".lua")) {
        throw ScriptError{std::format("\"{}\" is not the path of a script, such as res://scripts/player.lua", path)};
    }
    return path;
}

// --- Members of objects and scripts --------------------------------------------------------------------------------

int getComponent(Runtime& runtime, lua_State* L) {
    const GameObject& object = runtime.checkOwner(L, 1);
    runtime.pushComponent(L, object.getComponent(checkComponentType(runtime, L, 2)));
    return 1;
}

int getComponents(Runtime& runtime, lua_State* L) {
    const GameObject& object = runtime.checkOwner(L, 1);
    const TypeInfo& type = checkComponentType(runtime, L, 2);
    lua_newtable(L);
    lua_Integer count = 0;
    for (const Component* component : object.allComponents()) {
        if (component->type() && component->type()->isA(type) && !component->isDestroyed()) {
            runtime.pushComponent(L, component);
            lua_rawseti(L, -2, ++count);
        }
    }
    return 1;
}

int hasComponent(Runtime& runtime, lua_State* L) {
    const GameObject& object = runtime.checkOwner(L, 1);
    lua_pushboolean(L, object.getComponent(checkComponentType(runtime, L, 2)) != nullptr);
    return 1;
}

int addComponent(Runtime& runtime, lua_State* L) {
    GameObject& object = runtime.checkOwner(L, 1);
    const TypeInfo& type = checkComponentType(runtime, L, 2);
    std::vector<std::pair<const collie::Property*, collie::Var>> values;
    if (!lua_isnoneornil(L, 3)) {
        if (!lua_istable(L, 3)) {
            wrongArgument(L, 3, "a table of properties");
        }
        // Everything is checked before the component is added.
        for (lua_pushnil(L); lua_next(L, 3); lua_pop(L, 1)) {
            const std::string name = lua_type(L, -2) == LUA_TSTRING ? lua_tostring(L, -2) : describe(L, -2);
            const collie::Property* property = type.findProperty(name);
            if (!property || property->readOnly) {
                throw ScriptError{std::format("{} has no property \"{}\" that can be set", type.name, name)};
            }
            try {
                values.emplace_back(property, runtime.read(L, -1, property->type));
            } catch (ScriptError& error) {
                throw ScriptError{std::format("{}.{}: {}", type.name, name, error.text)};
            }
        }
        // Lua has no fixed order for tables, so the order of registration is used.
        std::ranges::sort(values, {}, [](const auto& entry) { return entry.first; });
    }
    Component* component = orThrow(object.addComponent(type));
    for (auto& [property, value] : values) {
        if (const auto result = property->set(TypeInfo::pointer(*component), std::move(value)); !result) {
            orThrow(component->destroy());
            throw ScriptError{std::format("{}.{}: {}", type.name, property->name, result.error().text())};
        }
    }
    runtime.pushComponent(L, component);
    return 1;
}

int getScript(Runtime& runtime, lua_State* L) {
    const GameObject& object = runtime.checkOwner(L, 1);
    const std::string path = checkScriptPath(L, 2);
    for (const Script* script : object.getComponents<Script>()) {
        if (script->script().path() == path) {
            Runtime::pushInstance(L, *script);
            return 1;
        }
    }
    lua_pushnil(L);
    return 1;
}

int addScript(Runtime& runtime, lua_State* L) {
    GameObject& object = runtime.checkOwner(L, 1);
    const std::string path = checkScriptPath(L, 2);
    auto asset = runtime.world().assets().load<ScriptAsset>(path, "a script");
    if (const ScriptClass* type = asset ? runtime.classFor(path) : nullptr) {
        object.addRequirements(type->requirements);
    }
    auto* script = object.addComponent<Script>();
    orThrow(script->setScript(std::move(asset)));
    Runtime::pushInstance(L, *script);
    if (lua_isnil(L, -1)) {
        orThrow(script->destroy());
        throw ScriptError{std::format("{} did not load", path)};
    }
    return 1;
}

int isValid(Runtime& runtime, lua_State* L) {
    const Runtime::HandleData* handle = runtime.testHandle(L, 1);
    if (!handle) {
        wrongArgument(L, 1, "a GameObject or component. Methods are called with a colon");
    }
    const corgi::World& world = runtime.world();
    lua_pushboolean(L, handle->component
                           ? world.find(Handle<Component>{handle->index, handle->generation}) != nullptr
                           : world.find(Handle<GameObject>{handle->index, handle->generation}) != nullptr);
    return 1;
}

int destroyComponent(Runtime& runtime, lua_State* L) {
    Component& component = runtime.checkComponent(L, 1);
    if (dynamic_cast<const corgi::Transform*>(&component)) {
        throw ScriptError{"a Transform cannot be destroyed"};
    }
    orThrow(component.destroy());
    return 0;
}

int destroyScript(Runtime& runtime, lua_State* L) {
    orThrow(runtime.checkScript(L, 1).destroy());
    return 0;
}

// --- Events --------------------------------------------------------------------------------------------------------

int subscribeTo(Runtime& runtime, lua_State* L, corgi::EventChannel& channel, int owner) {
    Script& script = runtime.checkScript(L, owner);
    const std::string event = checkText(L, owner + 1);
    if (!lua_isfunction(L, owner + 2)) {
        wrongArgument(L, owner + 2, "a function");
    }
    lua_pushvalue(L, owner + 2);
    auto handler = std::make_shared<LuaRef>(runtime.keep(L));
    const Handle<Component> handle = script.handle();
    corgi::Subscription subscription = orThrow(
        channel.subscribe(script, event, [&runtime, handler, handle](const collie::VarStruct& fields) {
            MUTT_PROFILE_SCOPE_AS(Script, placeOf(runtime.currentState(), *handler));
            const auto* target = static_cast<const Script*>(runtime.world().find(handle));
            const Runtime::ScriptScope scope(runtime, target);
            runtime.run([&](lua_State* state) {
                handler->push(state);
                Runtime::pushInstance(state, *target);
                runtime.push(state, fields);
                lua_call(state, 2, 0);
            });
        }));
    new (lua_newuserdatauv(L, sizeof(corgi::Subscription), 0)) corgi::Subscription(std::move(subscription));
    luaL_setmetatable(L, subscriptionType);
    return 1;
}

int subscribeScript(Runtime& runtime, lua_State* L) {
    return subscribeTo(runtime, L, runtime.checkScript(L, 1).gameObject().events(), 1);
}
int subscribeObject(Runtime& runtime, lua_State* L) {
    return subscribeTo(runtime, L, runtime.checkObject(L, 1).events(), 2);
}
int subscribeWorld(Runtime& runtime, lua_State* L) { return subscribeTo(runtime, L, runtime.world().events(), 1); }

void emitOn(Runtime& runtime, lua_State* L, corgi::EventChannel& channel, int event) {
    const std::string name = checkText(L, event);
    const corgi::EventType* type = runtime.world().eventDispatcher().find(name);
    if (!type) {
        throw ScriptError{std::format("there is no event called \"{}\". Declare it with World.defineEvent", name)};
    }
    orThrow(channel.emit(name, runtime.readEvent(L, event + 1, *type)));
}

int emitObject(Runtime& runtime, lua_State* L) {
    emitOn(runtime, L, runtime.checkObject(L, 1).events(), 2);
    return 0;
}
int emitWorld(Runtime& runtime, lua_State* L) {
    runtime.refuseWhileDeclaring("World.emit");
    emitOn(runtime, L, runtime.world().events(), 1);
    return 0;
}

int defineEvent(Runtime& runtime, lua_State* L) {
    const std::string name = checkText(L, 1);
    const collie::PropertyType names{
        .kind = collie::Kind::Array,
        .element = std::make_shared<const collie::PropertyType>(collie::PropertyType{.kind = collie::Kind::String})};
    std::vector<std::string> fields;
    if (!lua_isnoneornil(L, 2)) {
        const collie::Var list = runtime.read(L, 2, names);
        for (const collie::Var& field : *list.get<collie::VarList>()) {
            fields.push_back(*field.get<std::string>());
        }
    }
    runtime.defineEvent(name, std::move(fields));
    return 0;
}

int cancelSubscription(Runtime&, lua_State* L) {
    auto* subscription = static_cast<corgi::Subscription*>(luaL_testudata(L, 1, subscriptionType));
    if (!subscription) {
        wrongArgument(L, 1, "a subscription");
    }
    subscription->cancel();
    return 0;
}

int freeSubscription(lua_State* L) {
    std::destroy_at(static_cast<corgi::Subscription*>(lua_touserdata(L, 1)));
    return 0;
}

// --- Log -----------------------------------------------------------------------------------------------------------

template <beagle::Severity severity>
int log(Runtime&, lua_State* L) {
    luaL_where(L, 1);
    const std::string where = lua_tostring(L, -1);
    std::size_t length = 0;
    const char* text = luaL_tolstring(L, 1, &length);
    if (beagle::logger().accepts(severity)) {
        beagle::logger().write(severity, "script", where + std::string(text, length));
    }
    return 0;
}

// --- Fields of every object ------------------------------------------------------------------------------------------

void getOwner(Runtime& runtime, lua_State* L, Reflected& object) {
    runtime.pushObject(L, &static_cast<Component&>(object).gameObject());
}
void getTransform(Runtime& runtime, lua_State* L, Reflected& object) {
    runtime.pushComponent(L, &static_cast<Component&>(object).transform());
}
void getEnabled(Runtime&, lua_State* L, Reflected& object) {
    lua_pushboolean(L, static_cast<Component&>(object).enabled());
}
void setEnabled(Runtime&, lua_State* L, Reflected& object, int value) {
    if (!lua_isboolean(L, value)) {
        throw ScriptError{std::format("enabled: expected true or false, but got {}", describe(L, value))};
    }
    if (dynamic_cast<const corgi::Transform*>(&object)) {
        throw ScriptError{"a Transform cannot be disabled"};
    }
    static_cast<Component&>(object).setEnabled(lua_toboolean(L, value) != 0);
}

// --- The list ------------------------------------------------------------------------------------------------------

struct BuiltIn {
    BuiltInMember member;
    // nullptr for fields, and for functions that sandbox.cpp and values.cpp add.
    lua_CFunction function;
};

template <int (*Function)(Runtime&, lua_State*)>
constexpr lua_CFunction bound = Runtime::guarded<Function>;

const BuiltIn builtIns[] = {
    {{"", "Vec2", "Vec2(x, y)", "Creates a vector."}, nullptr},
    {{"", "Rect", "Rect(x, y, width, height)", "Creates a rectangle."}, nullptr},
    {{"", "Color", "Color(r, g, b, a)", "Creates a colour from numbers between 0 and 1, or from text such as \"#FF8000FF\"."}, nullptr},
    {{"", "print", "print(...)", "The same as Log.info, for any number of values."}, nullptr},
    {{"", "require", "require(name)", "Runs a script file once and returns its result. \"scripts.player\" is res://scripts/player.lua."}, nullptr},

    {{"Vec2", "zero", "Vec2.zero", "The vector (0, 0)."}, nullptr},
    {{"Vec2", "x", "vector.x", "The horizontal part. Read-only."}, nullptr},
    {{"Vec2", "y", "vector.y", "The vertical part. Read-only."}, nullptr},
    {{"Vec2", "length", "vector:length()", "The length."}, bound<vec2Length>},
    {{"Vec2", "normalized", "vector:normalized()", "The same direction with a length of 1. The zero vector stays zero."}, bound<vec2Normalized>},
    {{"Vec2", "dot", "vector:dot(other)", "The dot product."}, bound<vec2Dot>},
    {{"Vec2", "distance", "vector:distance(other)", "The distance between two points."}, bound<vec2Distance>},
    {{"Vec2", "angle", "vector:angle()", "The direction in degrees, counterclockwise from the right."}, bound<vec2Angle>},
    {{"Vec2", "rotated", "vector:rotated(degrees)", "The vector turned counterclockwise."}, bound<vec2Rotated>},
    {{"Rect", "x", "rect.x", "The left edge. Read-only."}, nullptr},
    {{"Rect", "y", "rect.y", "The bottom edge in the world. Read-only."}, nullptr},
    {{"Rect", "width", "rect.width", "The width. Read-only."}, nullptr},
    {{"Rect", "height", "rect.height", "The height. Read-only."}, nullptr},
    {{"Rect", "contains", "rect:contains(point)", "Whether a point is inside."}, bound<rectContains>},
    {{"Color", "r", "color.r", "Red. Read-only."}, nullptr},
    {{"Color", "g", "color.g", "Green. Read-only."}, nullptr},
    {{"Color", "b", "color.b", "Blue. Read-only."}, nullptr},
    {{"Color", "a", "color.a", "Opacity. Read-only."}, nullptr},

    {{"GameObject", "getComponent", "object:getComponent(type)", "The first component of a type or a type based on it, or nil."}, bound<getComponent>},
    {{"GameObject", "getComponents", "object:getComponents(type)", "All components of a type or a type based on it."}, bound<getComponents>},
    {{"GameObject", "hasComponent", "object:hasComponent(type)", "Whether the object has a component of a type."}, bound<hasComponent>},
    {{"GameObject", "addComponent", "object:addComponent(type, properties)", "Adds a component. The table of properties is optional."}, bound<addComponent>},
    {{"GameObject", "getScript", "object:getScript(path)", "The instance of a script on this object, or nil."}, bound<getScript>},
    {{"GameObject", "addScript", "object:addScript(path)", "Adds a script and returns its instance."}, bound<addScript>},
    {{"GameObject", "emit", "object:emit(event, data)", "Sends an event to this object."}, bound<emitObject>},
    {{"GameObject", "subscribe", "object:subscribe(self, event, handler)", "Calls handler(self, event) for events of this object. Returns the subscription."}, bound<subscribeObject>},
    {{"GameObject", "isValid", "object:isValid()", "False once the object is gone."}, bound<isValid>},

    {{"Component", "gameObject", "component.gameObject", "The object it belongs to. Read-only."}, nullptr},
    {{"Component", "enabled", "component.enabled", "Turns the component on or off."}, nullptr},
    {{"Component", "destroy", "component:destroy()", "Removes the component in step 6 of the frame."}, bound<destroyComponent>},
    {{"Component", "isValid", "component:isValid()", "False once the component is gone."}, bound<isValid>},

    {{"Script", "gameObject", "self.gameObject", "The object the script belongs to. Read-only."}, nullptr},
    {{"Script", "transform", "self.transform", "The transform of the object. Read-only."}, nullptr},
    {{"Script", "enabled", "self.enabled", "Turns this script on or off."}, nullptr},
    {{"Script", "getComponent", "self:getComponent(type)", "The same as on the GameObject."}, bound<getComponent>},
    {{"Script", "getComponents", "self:getComponents(type)", "The same as on the GameObject."}, bound<getComponents>},
    {{"Script", "getScript", "self:getScript(path)", "The same as on the GameObject."}, bound<getScript>},
    {{"Script", "subscribe", "self:subscribe(event, handler)", "Calls handler(self, event) for events of the script's own object. Returns the subscription."}, bound<subscribeScript>},
    {{"Script", "destroy", "self:destroy()", "Removes this script from its object in step 6 of the frame."}, bound<destroyScript>},

    {{"Script", "start", "self:start(function)", "Runs function(self) as a task until its first wait. Returns the task."}, bound<startTask>},
    {{"Script", "after", "self:after(seconds, function)", "Calls function(self) once, after a time of the game. It can wait like a task. Returns the task."}, bound<startAfter>},
    {{"Script", "every", "self:every(seconds, function)", "Calls function(self) again and again. Calls that a slow frame missed are made up. Returns the task."}, bound<startEvery>},

    {{"Task", "cancel", "task:cancel()", "Ends the task. A task that cancels itself goes on until its next wait."}, bound<cancelTask>},
    {{"Task", "isRunning", "task:isRunning()", "False once the task has ended."}, bound<isTaskRunning>},

    {{"Wait", "seconds", "Wait.seconds(seconds)", "Waits for a time of the game."}, bound<waitForSeconds>},
    {{"Wait", "unscaledSeconds", "Wait.unscaledSeconds(seconds)", "Waits for real time, which ignores Time.timeScale and pauses."}, bound<waitForUnscaledSeconds>},
    {{"Wait", "frame", "Wait.frame()", "Waits until the next frame."}, bound<waitForFrame>},
    {{"Wait", "fixedStep", "Wait.fixedStep()", "Waits until the next fixed step."}, bound<waitForFixedStep>},
    {{"Wait", "event", "Wait.event(object, event)", "Waits for an event of an object, or of World, and returns it."}, bound<waitForEvent>},
    {{"Wait", "condition", "Wait.condition(function)", "Waits until the function returns true. It is called once per frame."}, bound<waitForCondition>},

    {{"Subscription", "cancel", "subscription:cancel()", "Ends the subscription early."}, bound<cancelSubscription>},

    {{"World", "emit", "World.emit(event, data)", "Sends an event on the world channel."}, bound<emitWorld>},
    {{"World", "subscribe", "World.subscribe(self, event, handler)", "Calls handler(self, event) for events on the world channel. Returns the subscription."}, bound<subscribeWorld>},
    {{"World", "defineEvent", "World.defineEvent(name, fields)", "Declares an event and the names of its fields. Doing so again with the same fields does nothing."}, bound<defineEvent>},

    {{"Property", "object", "Property.object()", "Declares a script property that refers to a GameObject."}, bound<propertyObject>},
    {{"Property", "component", "Property.component(type)", "Declares a script property that refers to a component of a type."}, bound<propertyComponent>},
    {{"Property", "asset", "Property.asset(type)", "Declares a script property that names an asset, such as a \"Texture\". Its value is the path."}, bound<propertyAsset>},
    {{"Property", "array", "Property.array(item)", "Declares a script property that is a list. The item is an example of what it holds, such as 0 or Vec2.zero."}, bound<propertyArray>},

    {{"Log", "debug", "Log.debug(text)", "Writes a message that is only shown in development builds."}, bound<log<beagle::Severity::Debug>>},
    {{"Log", "info", "Log.info(text)", "Writes a message to the log."}, bound<log<beagle::Severity::Info>>},
    {{"Log", "warn", "Log.warn(text)", "Writes a warning to the log."}, bound<log<beagle::Severity::Warning>>},
    {{"Log", "error", "Log.error(text)", "Writes an error to the log. The script continues."}, bound<log<beagle::Severity::Error>>},
};

}  // namespace

std::span<const BuiltInMember> builtInMembers() {
    static const std::vector<BuiltInMember> members = [] {
        std::vector<BuiltInMember> list;
        for (const BuiltIn& builtIn : builtIns) {
            list.push_back(builtIn.member);
        }
        return list;
    }();
    return members;
}

void addBuiltInFunctions(lua_State* L, std::string_view owner) {
    for (const BuiltIn& builtIn : builtIns) {
        if (builtIn.function && builtIn.member.owner == owner) {
            lua_pushcfunction(L, builtIn.function);
            lua_setfield(L, -2, builtIn.member.name);
        }
    }
}

bool isReservedName(std::string_view name) {
    constexpr std::string_view others[] = {"executionOrder", "properties", "requires"};
    return std::ranges::find(others, name) != std::end(others) ||
           std::ranges::find(callbackNames, name) != callbackNames.end() ||
           std::ranges::any_of(builtIns, [&](const BuiltIn& builtIn) {
               return std::string_view(builtIn.member.owner) == "Script" && builtIn.member.name == name;
           });
}

// --- Handles -------------------------------------------------------------------------------------------------------

void Runtime::pushHandle(lua_State* L, HandleData data, const LuaRef& metatable) {
    const auto key = static_cast<lua_Integer>((std::uint64_t{data.generation} << 32) | data.index);
    lua_rawgetp(L, LUA_REGISTRYINDEX, data.component ? &componentHandlesKey : &objectHandlesKey);
    if (lua_rawgeti(L, -1, key) == LUA_TNIL) {
        lua_pop(L, 1);
        new (lua_newuserdatauv(L, sizeof(HandleData), 0)) HandleData(data);
        metatable.push(L);
        lua_setmetatable(L, -2);
        lua_pushvalue(L, -1);
        lua_rawseti(L, -3, key);
    }
    lua_remove(L, -2);
}

void Runtime::pushObject(lua_State* L, const GameObject* object) {
    if (object) {
        pushHandle(L, {object->handle().index, object->handle().generation, false}, objectMetatable_);
    } else {
        lua_pushnil(L);
    }
}

void Runtime::pushComponent(lua_State* L, const Component* component) {
    if (component) {
        pushHandle(L, {component->handle().index, component->handle().generation, true},
                   metatableOf(L, component->type()));
    } else {
        lua_pushnil(L);
    }
}

const Runtime::HandleData* Runtime::testHandle(lua_State* L, int index) const {
    const void* data = lua_type(L, index) == LUA_TUSERDATA ? lua_touserdata(L, index) : nullptr;
    if (!data || !lua_getmetatable(L, index)) {
        return nullptr;
    }
    const bool isHandle = lua_rawgetp(L, -1, &handleKey) != LUA_TNIL;
    lua_pop(L, 2);
    return isHandle ? static_cast<const HandleData*>(data) : nullptr;
}

const Runtime::SharedData* Runtime::testShared(lua_State* L, int index) {
    const void* data = lua_type(L, index) == LUA_TUSERDATA ? lua_touserdata(L, index) : nullptr;
    if (!data || !lua_getmetatable(L, index)) {
        return nullptr;
    }
    const bool isShared = lua_rawgetp(L, -1, &sharedKey) != LUA_TNIL;
    lua_pop(L, 2);
    return isShared ? static_cast<const SharedData*>(data) : nullptr;
}

namespace {

int freeShared(lua_State* L) {
    std::destroy_at(static_cast<Runtime::SharedData*>(lua_touserdata(L, 1)));
    // Another finalizer could still use the object. It is no longer one then.
    lua_pushnil(L);
    lua_setmetatable(L, 1);
    return 0;
}

int sharedEquals(lua_State* L) {
    const auto* a = Runtime::testShared(L, 1);
    const auto* b = Runtime::testShared(L, 2);
    lua_pushboolean(L, a && b && a->object == b->object);
    return 1;
}

int sharedToString(lua_State* L) {
    luaL_getmetafield(L, 1, "__name");
    return 1;
}

}  // namespace

void Runtime::pushShared(lua_State* L, const collie::SharedObject& object) {
    const auto& value = *object;  // clang warns about operators inside typeid
    const TypeInfo* type = world_.registry().find(typeid(value));
    MUTT_ASSERT_MSG(type, "the type of the object is not registered");
    if (!type) {
        lua_pushnil(L);
        return;
    }
    LuaRef& metatable = componentMetatables_[type];
    if (!metatable) {
        lua_newtable(L);
        addMembers(L, *type, false);
        metatable = makeHandleMetatable(L, type->name.c_str());
        metatable.push(L);
        lua_pushnil(L);
        lua_rawsetp(L, -2, &handleKey);
        lua_pushboolean(L, true);
        lua_rawsetp(L, -2, &sharedKey);
        const luaL_Reg functions[] = {
            {"__gc", freeShared}, {"__eq", sharedEquals}, {"__tostring", sharedToString}, {nullptr, nullptr}};
        luaL_setfuncs(L, functions, 0);
        lua_pop(L, 1);
    }
    new (lua_newuserdatauv(L, sizeof(SharedData), 0)) SharedData{type, object};
    metatable.push(L);
    lua_setmetatable(L, -2);
}

Reflected& Runtime::checkOwnerOfMember(lua_State* L, int index) const {
    const SharedData* shared = testShared(L, index);
    return shared ? *shared->object : checkHandle(L, index);
}

Reflected& Runtime::checkHandle(lua_State* L, int index) const {
    const HandleData* handle = testHandle(L, index);
    if (!handle) {
        wrongArgument(L, index, "a GameObject or component. Methods are called with a colon");
    }
    return handle->component ? static_cast<Reflected&>(checkComponent(L, index))
                             : static_cast<Reflected&>(checkObject(L, index));
}

GameObject& Runtime::checkObject(lua_State* L, int index) const {
    const HandleData* handle = testHandle(L, index);
    if (!handle || handle->component) {
        wrongArgument(L, index, "a GameObject. Methods are called with a colon");
    }
    GameObject* object = world_.find(Handle<GameObject>{handle->index, handle->generation});
    if (!object) {
        throw ScriptError{"the GameObject no longer exists. Use isValid() to check before using it"};
    }
    return *object;
}

Component& Runtime::checkComponent(lua_State* L, int index) const {
    const HandleData* handle = testHandle(L, index);
    if (!handle || !handle->component) {
        wrongArgument(L, index, "a component. Methods are called with a colon");
    }
    Component* component = world_.find(Handle<Component>{handle->index, handle->generation});
    if (!component) {
        throw ScriptError{std::format("the {} no longer exists. Use isValid() to check before using it",
                                      describe(L, index).substr(2))};
    }
    return *component;
}

GameObject& Runtime::checkOwner(lua_State* L, int index) const {
    const Script* script = findScript(L, index);
    return script ? script->gameObject() : checkObject(L, index);
}

namespace {

int handleEquals(lua_State* L) {
    // Every object has only one handle in Lua, so equal ones are the same value.
    lua_pushboolean(L, lua_rawequal(L, 1, 2));
    return 1;
}

int handleToString(Runtime& runtime, lua_State* L) {
    luaL_getmetafield(L, 1, "__name");
    const std::string type = lua_tostring(L, -1);
    std::string text;
    try {
        const std::string& name =
            type == "GameObject" ? runtime.checkObject(L, 1).name() : runtime.checkComponent(L, 1).gameObject().name();
        text = type == "GameObject" ? std::format("GameObject \"{}\"", name) : std::format("{} of \"{}\"", type, name);
    } catch (const ScriptError&) {
        text = type + " (destroyed)";
    }
    lua_pushlstring(L, text.data(), text.size());
    return 1;
}

}  // namespace

LuaRef Runtime::makeHandleMetatable(lua_State* L, const char* name) {
    const int members = lua_gettop(L);
    lua_newtable(L);
    lua_pushstring(L, name);
    lua_setfield(L, -2, "__name");
    lua_pushvalue(L, members);
    lua_pushcclosure(L, guarded<handleIndex>, 1);
    lua_setfield(L, -2, "__index");
    lua_pushvalue(L, members);
    lua_pushcclosure(L, guarded<handleNewIndex>, 1);
    lua_setfield(L, -2, "__newindex");
    lua_pushcfunction(L, handleEquals);
    lua_setfield(L, -2, "__eq");
    lua_pushcfunction(L, guarded<handleToString>);
    lua_setfield(L, -2, "__tostring");
    lua_pushboolean(L, false);
    lua_setfield(L, -2, "__metatable");
    lua_pushboolean(L, true);
    lua_rawsetp(L, -2, &handleKey);
    LuaRef metatable = keep(L);
    lua_pop(L, 1);
    return metatable;
}

const LuaRef& Runtime::metatableOf(lua_State* L, const TypeInfo* type) {
    LuaRef& metatable = componentMetatables_[type];
    if (!metatable) {
        lua_newtable(L);
        addBuiltInFunctions(L, "Component");
        addField(L, {.name = "gameObject", .get = getOwner});
        addField(L, {.name = "enabled", .get = getEnabled, .set = setEnabled});
        if (type) {
            addMembers(L, *type, false);
        }
        metatable = makeHandleMetatable(L, type ? type->name.c_str() : "Component");
    }
    return metatable;
}

// --- Members from Collie's registry --------------------------------------------------------------------------------

void Runtime::addField(lua_State* L, Field field) {
    const std::string name = field.property ? field.property->name : field.name;
    fields_.push_back(std::move(field));
    lua_pushlightuserdata(L, &fields_.back());
    lua_setfield(L, -2, name.c_str());
}

void Runtime::addMembers(lua_State* L, const TypeInfo& type, bool service) {
    for (const collie::Property& property : type.properties) {
        addField(L, {.name = type.name + "." + property.name, .property = &property});
    }
    for (const collie::Method& method : type.methods) {
        lua_pushlightuserdata(L, const_cast<collie::Method*>(&method));
        lua_pushlightuserdata(L, const_cast<TypeInfo*>(&type));
        lua_pushboolean(L, service);
        lua_pushcclosure(L, guarded<callMethod>, 3);
        lua_setfield(L, -2, method.name.c_str());
    }
}

int Runtime::callMethod(Runtime& runtime, lua_State* L) {
    const auto& method = *static_cast<const collie::Method*>(lua_touserdata(L, lua_upvalueindex(1)));
    const auto& type = *static_cast<const TypeInfo*>(lua_touserdata(L, lua_upvalueindex(2)));
    const bool service = lua_toboolean(L, lua_upvalueindex(3)) != 0;
    const auto name = [&] { return type.name + (service ? "." : ":") + method.name; };  // for messages
    Reflected* object = nullptr;
    int first = 1;
    if (service) {
        if (runtime.isDeclaring()) {
            runtime.refuseWhileDeclaring(name());
        }
        object = runtime.world_.findService(type.cppType);
        if (!object) {
            throw ScriptError{type.name + " is not available in this world"};
        }
    } else {
        first = 2;
        object = &runtime.checkOwnerOfMember(L, 1);
        // The function can be called with any object as self.
        const auto* component = dynamic_cast<const Component*>(object);
        const bool matches = component ? component->type() && component->type()->isA(type)
                                       : type.cppType == std::type_index(typeid(*object));
        if (!matches) {
            throw ScriptError{std::format("{} cannot be used on {}", name(), describe(L, 1))};
        }
    }

    Task* task = method.waits ? &runtime.tasks_->current(L, name().c_str()) : nullptr;
    // Without the function that receives the result.
    const std::size_t most = method.parameters.size() - (task ? 1 : 0);
    const int count = lua_gettop(L) - first + 1;
    struct Arguments {
        std::vector<std::vector<collie::Var>>& free;
        std::vector<collie::Var> list{};
        explicit Arguments(std::vector<std::vector<collie::Var>>& lists) : free(lists) {
            if (!free.empty()) {
                list = std::move(free.back());
                free.pop_back();
            }
        }
        ~Arguments() {
            list.clear();
            free.push_back(std::move(list));
        }
        Arguments(const Arguments&) = delete;
        Arguments& operator=(const Arguments&) = delete;
    } kept(runtime.freeArguments_);
    std::vector<collie::Var>& arguments = kept.list;
    for (int i = 0; i < count && static_cast<std::size_t>(i) < most; ++i) {
        const collie::Parameter& parameter = method.parameters[static_cast<std::size_t>(i)];
        try {
            arguments.push_back(runtime.read(L, first + i, parameter.type));
        } catch (ScriptError& error) {
            throw ScriptError{std::format("{}: {}: {}", name(), parameter.name, error.text)};
        }
    }
    if (static_cast<std::size_t>(std::max(count, 0)) > most) {
        throw ScriptError{std::format("{} takes at most {} argument(s), but got {}", name(), most, count)};
    }
    if (task) {
        arguments.resize(most);
        arguments.push_back(std::shared_ptr<collie::Opaque>(runtime.tasks_->callbackForCurrent()));
    }
    auto result = method.callWith(TypeInfo::pointer(*object), arguments);
    if (!result) {
        throw ScriptError{std::format("{}: {}", name(), result.error().text())};
    }
    if (task) {
        runtime.tasks_->wait(*task, Task::Wait::Event);
        return lua_yield(L, 0);
    }
    if (method.results.size() > 1) {
        const auto& values = *result->get<collie::VarList>();
        for (const collie::Var& value : values) {
            runtime.push(L, value);
        }
        return static_cast<int>(values.size());
    }
    if (method.results.empty()) {
        return 0;
    }
    runtime.push(L, *result);
    return 1;
}

void Runtime::getField(Runtime& runtime, lua_State* L, const Field& field, Reflected& object) {
    if (field.property) {
        runtime.push(L, field.property->get(TypeInfo::pointer(object)));
    } else {
        field.get(runtime, L, object);
    }
}

void Runtime::setField(Runtime& runtime, lua_State* L, const Field& field, Reflected& object, int value) {
    if (!field.property) {
        if (!field.set) {
            throw ScriptError{field.name + " is read-only"};
        }
        field.set(runtime, L, object, value);
        return;
    }
    if (field.property->readOnly) {
        throw ScriptError{field.name + " is read-only"};
    }
    try {
        orThrow(field.property->set(TypeInfo::pointer(object), runtime.read(L, value, field.property->type)));
    } catch (ScriptError& error) {
        throw ScriptError{field.name + ": " + error.text};
    }
}

namespace {

// Looks up the key at index 2 in the table of members, which is an upvalue. Leaves a function on the stack.
const Field* findMember(lua_State* L, int members) {
    lua_pushvalue(L, 2);
    if (lua_rawget(L, members) == LUA_TLIGHTUSERDATA) {
        const auto* field = static_cast<const Field*>(lua_touserdata(L, -1));
        lua_pop(L, 1);
        return field;
    }
    return nullptr;
}

[[noreturn]] void noMember(lua_State* L, const std::string& owner) {
    throw ScriptError{std::format("{} has no property or method \"{}\"", owner, luaL_tolstring(L, 2, nullptr))};
}

}  // namespace

int Runtime::handleIndex(Runtime& runtime, lua_State* L) {
    if (const Field* field = findMember(L, lua_upvalueindex(1))) {
        getField(runtime, L, *field, runtime.checkOwnerOfMember(L, 1));
    } else if (lua_isnil(L, -1)) {
        noMember(L, describe(L, 1).substr(2));
    }
    return 1;
}

int Runtime::handleNewIndex(Runtime& runtime, lua_State* L) {
    const Field* field = findMember(L, lua_upvalueindex(1));
    if (!field) {
        noMember(L, describe(L, 1).substr(2));
    }
    setField(runtime, L, *field, runtime.checkOwnerOfMember(L, 1), 3);
    return 0;
}

int Runtime::serviceIndex(Runtime& runtime, lua_State* L) {
    const auto& type = *static_cast<const TypeInfo*>(lua_touserdata(L, lua_upvalueindex(2)));
    if (const Field* field = findMember(L, lua_upvalueindex(1))) {
        runtime.refuseWhileDeclaring(field->name);
        Reflected* service = runtime.world_.findService(type.cppType);
        if (!service) {
            throw ScriptError{type.name + " is not available in this world"};
        }
        getField(runtime, L, *field, *service);
    } else if (lua_isnil(L, -1)) {
        noMember(L, type.name);
    }
    return 1;
}

int Runtime::serviceNewIndex(Runtime& runtime, lua_State* L) {
    const auto& type = *static_cast<const TypeInfo*>(lua_touserdata(L, lua_upvalueindex(2)));
    const Field* field = findMember(L, lua_upvalueindex(1));
    if (field) {
        runtime.refuseWhileDeclaring(field->name);
    }
    Reflected* service = runtime.world_.findService(type.cppType);
    if (!field || !service) {
        noMember(L, type.name);
    }
    setField(runtime, L, *field, *service, 3);
    return 0;
}

// --- Script instances ------------------------------------------------------------------------------------------------

// Upvalues: the table that the file returned, the members that the engine adds, and the declared properties.
int Runtime::instanceIndex(Runtime& runtime, lua_State* L) {
    if (findProperty(L, lua_upvalueindex(3))) {
        pushValues(L, 1);
        lua_pushvalue(L, 2);
        lua_rawget(L, -2);
        return 1;
    }
    lua_pushvalue(L, 2);
    if (lua_gettable(L, lua_upvalueindex(1)) != LUA_TNIL) {
        return 1;
    }
    lua_pop(L, 1);
    if (const Field* field = findMember(L, lua_upvalueindex(2))) {
        getField(runtime, L, *field, runtime.checkScript(L, 1));
    }
    return 1;
}

// Upvalues: the members that the engine adds, and the declared properties.
int Runtime::instanceNewIndex(Runtime& runtime, lua_State* L) {
    if (const collie::Property* property = findProperty(L, lua_upvalueindex(2))) {
        Script& script = runtime.checkScript(L, 1);
        try {
            orThrow(property->set(TypeInfo::pointer(script), runtime.read(L, 3, property->type)));
        } catch (ScriptError& error) {
            throw ScriptError{property->name + ": " + error.text};
        }
        return 0;
    }
    if (const Field* field = findMember(L, lua_upvalueindex(1))) {
        setField(runtime, L, *field, runtime.checkScript(L, 1), 3);
        return 0;
    }
    if (lua_type(L, 2) == LUA_TSTRING && isReservedName(lua_tostring(L, 2))) {
        throw ScriptError{std::format("the name \"{}\" is reserved for the engine", lua_tostring(L, 2))};
    }
    lua_settop(L, 3);
    lua_rawset(L, 1);
    return 0;
}

// --- Setup ---------------------------------------------------------------------------------------------------------

void Runtime::addBindings(lua_State* L) {
    for (const char* key : {&objectHandlesKey, &componentHandlesKey}) {
        lua_newtable(L);
        lua_newtable(L);
        lua_pushliteral(L, "v");
        lua_setfield(L, -2, "__mode");
        lua_setmetatable(L, -2);
        lua_rawsetp(L, LUA_REGISTRYINDEX, key);
    }

    lua_newtable(L);
    addBuiltInFunctions(L, "GameObject");
    if (const TypeInfo* type = world_.registry().find<GameObject>()) {
        addMembers(L, *type, false);
    }
    objectMetatable_ = makeHandleMetatable(L, "GameObject");

    lua_newtable(L);
    addBuiltInFunctions(L, "Script");
    addField(L, {.name = "gameObject", .get = getOwner});
    addField(L, {.name = "transform", .get = getTransform});
    addField(L, {.name = "enabled", .get = getEnabled, .set = setEnabled});
    instanceMembers_ = keep(L);

    luaL_newmetatable(L, subscriptionType);
    lua_newtable(L);
    addBuiltInFunctions(L, subscriptionType);
    lua_setfield(L, -2, "__index");
    lua_pushcfunction(L, freeSubscription);
    lua_setfield(L, -2, "__gc");
    lua_pushboolean(L, false);
    lua_setfield(L, -2, "__metatable");
    lua_pop(L, 1);

    addTaskType(L);

    for (const char* name : {"World", "Log", "Property", "Wait"}) {
        lua_newtable(L);
        addBuiltInFunctions(L, name);
        makeReadOnly(L, name);
        lua_setglobal(L, name);
    }

    // Looked up again for each use, because other modules add their services later.
    for (const auto& type : world_.registry().types()) {
        if (type->kind != TypeKind::Service) {
            continue;
        }
        lua_newtable(L);
        lua_newtable(L);
        lua_newtable(L);
        addMembers(L, *type, true);
        lua_pushvalue(L, -1);
        lua_pushlightuserdata(L, type.get());
        lua_pushcclosure(L, guarded<serviceIndex>, 2);
        lua_setfield(L, -3, "__index");
        lua_pushlightuserdata(L, type.get());
        lua_pushcclosure(L, guarded<serviceNewIndex>, 2);
        lua_setfield(L, -2, "__newindex");
        lua_pushboolean(L, false);
        lua_setfield(L, -2, "__metatable");
        lua_setmetatable(L, -2);
        lua_setglobal(L, type->name.c_str());
    }
}

}  // namespace mutt::husky
