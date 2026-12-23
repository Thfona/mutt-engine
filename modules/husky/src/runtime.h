#pragma once

#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>

#include <array>
#include <deque>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>

#include "mutt/basenji/assert.h"
#include "mutt/collie/registry.h"
#include "mutt/corgi/game_object.h"
#include "mutt/corgi/world.h"
#include "mutt/husky/script.h"

// Everything here is private to Husky. Lua is compiled as C++, so its errors are C++ exceptions (DEC-034). They and
// ScriptError never leave Runtime::attempt.

namespace mutt::husky {

// Thrown by functions that Lua calls. It becomes a Lua error with the place in the script.
struct ScriptError {
    std::string text;
};

struct LuaState {
    lua_State* L = nullptr;
    ~LuaState() {
        if (L) {
            lua_close(L);
        }
    }
};

// Keeps a Lua value alive. It may outlive the state.
class LuaRef {
public:
    LuaRef() = default;
    // Pops the value.
    LuaRef(const std::shared_ptr<LuaState>& state, lua_State* L)
        : state_(state), reference_(luaL_ref(L, LUA_REGISTRYINDEX)) {}
    ~LuaRef() { reset(); }
    LuaRef(LuaRef&& other) noexcept
        : state_(std::move(other.state_)), reference_(std::exchange(other.reference_, LUA_NOREF)) {}
    LuaRef& operator=(LuaRef&& other) noexcept {
        std::swap(state_, other.state_);
        std::swap(reference_, other.reference_);
        return *this;
    }
    explicit operator bool() const { return reference_ != LUA_NOREF; }
    void push(lua_State* L) const { lua_rawgeti(L, LUA_REGISTRYINDEX, reference_); }

private:
    void reset() {
        if (const auto state = state_.lock(); state && reference_ != LUA_NOREF) {
            luaL_unref(state->L, LUA_REGISTRYINDEX, reference_);
        }
        reference_ = LUA_NOREF;
    }
    std::weak_ptr<LuaState> state_;
    int reference_ = LUA_NOREF;
};

// A Lua value that passes through an event unchanged.
class LuaValue final : public collie::Opaque {
public:
    explicit LuaValue(LuaRef reference) : reference_(std::move(reference)) {}
    void push(lua_State* L) const { reference_.push(L); }

private:
    LuaRef reference_;
};

enum class Callback { Create, Enable, Start, FixedUpdate, Update, Disable, Destroy, Count };
inline constexpr std::array<const char*, static_cast<std::size_t>(Callback::Count)> callbackNames{
    "OnCreate", "OnEnable", "OnStart", "OnFixedUpdate", "OnUpdate", "OnDisable", "OnDestroy"};

// A script file that is used by components.
struct ScriptClass {
    std::string path;
    LuaRef metatable;  // of the instances
    std::array<LuaRef, static_cast<std::size_t>(Callback::Count)> functions;
    corgi::Callbacks callbacks = corgi::Callbacks::None;
    int executionOrder = 0;
    std::vector<collie::Requirement> requirements;
};

struct Script::Instance {
    const ScriptClass* type = nullptr;
    LuaRef table;
};

class Runtime;

// A member that is read and written like a variable.
struct Field {
    std::string name;  // with its owner, for messages
    const collie::Property* property = nullptr;
    // Used if there is no property. Without a setter, it is read-only.
    void (*get)(Runtime&, lua_State*, collie::Reflected&) = nullptr;
    void (*set)(Runtime&, lua_State*, collie::Reflected&, int value) = nullptr;
};

class Runtime {
public:
    explicit Runtime(corgi::World& world);

    corgi::World& world() const { return world_; }
    const std::shared_ptr<LuaState>& state() const { return state_; }
    LuaRef keep(lua_State* L) const { return LuaRef(state_, L); }

    // Calls a function that uses Lua, and returns the message and stack trace if it fails. Every way into Lua from C++
    // goes through this.
    template <class Function>
    std::optional<std::string> attempt(Function&& function) {
        lua_State* L = current_;
        MUTT_ASSERT_MAIN_THREAD();
        const int top = lua_gettop(L);
        if (!lua_checkstack(L, 8)) {
            return "stack overflow";
        }
        lua_pushcfunction(L, addTrace);
        lua_pushcfunction(L, (guarded<runAttempt<std::remove_reference_t<Function>>>));
        lua_pushlightuserdata(L, const_cast<void*>(static_cast<const void*>(&function)));
        const int status = lua_pcall(L, 1, 0, top + 1);
        std::optional<std::string> error;
        if (status != LUA_OK) {
            const char* text = lua_tostring(L, -1);
            error = text ? text : "unknown error";
        }
        lua_settop(L, top);
        return error;
    }
    // The same, but logs the error.
    template <class Function>
    bool run(Function&& function) {
        const auto error = attempt(std::forward<Function>(function));
        if (error) {
            report(*error);
        }
        return !error;
    }

    // --- Scripts ---

    // What a script file declares, once it has run. nullptr if it does not load.
    const ScriptClass* classFor(const std::string& path);
    // Loads the file of a script and makes an instance. nullptr if it does not load.
    std::unique_ptr<Script::Instance> instantiate(const Script& script);
    void call(const Script::Instance& instance, Callback callback, std::optional<float> argument = {});
    // Runs a file, unless that has happened already, and pushes what it returned.
    void pushFile(lua_State* L, const std::string& path);
    // Pushes nil if the script does not run.
    static void pushInstance(lua_State* L, const Script& script);
    // The component of a script instance, or nullptr if the value is something else. Throws if it is destroyed.
    Script* findScript(lua_State* L, int index) const;
    Script& checkScript(lua_State* L, int index) const;
    void collectGarbage();

    // --- Conversion ---

    // Handles are userdata, and each object has only one at a time, so that they also work as table keys.
    struct HandleData {
        std::uint32_t index;
        std::uint32_t generation;
        bool component;
    };
    // nullptr if the value is something else.
    const HandleData* testHandle(lua_State* L, int index) const;

    void push(lua_State* L, const collie::Var& var);
    collie::Var read(lua_State* L, int index, const collie::PropertyType& type);
    collie::VarStruct readEvent(lua_State* L, int index, const corgi::EventType& type);

    void pushObject(lua_State* L, const corgi::GameObject* object);
    void pushComponent(lua_State* L, const corgi::Component* component);
    // Throw if the value is something else, or if the object is destroyed.
    corgi::GameObject& checkObject(lua_State* L, int index) const;
    corgi::Component& checkComponent(lua_State* L, int index) const;
    // Accepts a GameObject or a script instance.
    corgi::GameObject& checkOwner(lua_State* L, int index) const;

    // Wraps a function so that ScriptError becomes a Lua error, and calls back into Lua use the right coroutine.
    template <int (*Function)(Runtime&, lua_State*)>
    static int guarded(lua_State* L) {
        Runtime& runtime = of(L);
        std::string text;
        try {
            struct Scope {
                Runtime& runtime;
                lua_State* before;
                Scope(Runtime& r, lua_State* now) : runtime(r), before(std::exchange(r.current_, now)) {}
                ~Scope() { runtime.current_ = before; }
            } scope(runtime, L);
            if (runtime.closing_) {
                throw ScriptError{"the game has ended"};
            }
            return Function(runtime, L);
        } catch (ScriptError& error) {
            text = std::move(error.text);
        } catch (const std::exception& error) {
            text = error.what();
        }
        luaL_where(L, 1);
        lua_pushlstring(L, text.data(), text.size());
        lua_concat(L, 2);
        return lua_error(L);
    }
    static Runtime& of(lua_State* L) { return **static_cast<Runtime**>(lua_getextraspace(L)); }

private:
    friend class ScriptService;

    struct File {
        enum class State { New, Loading, Done, Failed } state = State::New;
        labrador::AssetRef<ScriptAsset> asset;
        LuaRef result;
    };

    template <class Function>
    static int runAttempt(Runtime&, lua_State* L) {
        auto& function = *static_cast<Function*>(lua_touserdata(L, 1));
        lua_settop(L, 0);
        function(L);
        return 0;
    }
    static int addTrace(lua_State* L);
    static void report(const std::string& error);

    void openLibraries(lua_State* L);   // sandbox.cpp
    void addValueTypes(lua_State* L);   // values.cpp
    void addBindings(lua_State* L);     // bindings.cpp
    void protectGlobals(lua_State* L);  // sandbox.cpp

    void loadClass(lua_State* L, ScriptClass& type);
    void readRequirements(lua_State* L, int table, ScriptClass& type) const;

    void pushHandle(lua_State* L, HandleData data, const LuaRef& metatable);
    // Fills the table on top of the stack with the members of a type.
    void addMembers(lua_State* L, const collie::TypeInfo& type, bool service);
    void addField(lua_State* L, Field field);
    // Pops the table of members, and makes a metatable for handles.
    LuaRef makeHandleMetatable(lua_State* L, const char* name);
    const LuaRef& metatableOf(lua_State* L, const collie::TypeInfo* type);

    static int callMethod(Runtime& runtime, lua_State* L);
    static int handleIndex(Runtime& runtime, lua_State* L);
    static int handleNewIndex(Runtime& runtime, lua_State* L);
    static int serviceIndex(Runtime& runtime, lua_State* L);
    static int serviceNewIndex(Runtime& runtime, lua_State* L);
    static int instanceIndex(Runtime& runtime, lua_State* L);
    static int instanceNewIndex(Runtime& runtime, lua_State* L);
    static void getField(Runtime& runtime, lua_State* L, const Field& field, collie::Reflected& object);
    static void setField(Runtime& runtime, lua_State* L, const Field& field, collie::Reflected& object, int value);
    collie::Reflected& checkHandle(lua_State* L, int index) const;

    corgi::World& world_;
    std::shared_ptr<LuaState> state_ = std::make_shared<LuaState>();
    lua_State* current_ = nullptr;
    bool closing_ = false;

    std::map<std::string, File> files_;
    std::map<std::string, std::unique_ptr<ScriptClass>> classes_;
    std::deque<Field> fields_;
    LuaRef objectMetatable_;
    std::unordered_map<const collie::TypeInfo*, LuaRef> componentMetatables_;
    LuaRef instanceMembers_;
};

// --- Values (values.cpp) ----------------------------------------------------------------------------------------

void pushVec2(lua_State* L, Vec2 value);
void pushRect(lua_State* L, const Rect& value);
void pushColor(lua_State* L, Color value);
// nullptr if the value has another type.
const Vec2* testVec2(lua_State* L, int index);
const Rect* testRect(lua_State* L, int index);
const Color* testColor(lua_State* L, int index);

// --- Tools ------------------------------------------------------------------------------------------------------

// What a script passed, such as "a number" or "nothing", for messages.
std::string describe(lua_State* L, int index);
[[noreturn]] void wrongArgument(lua_State* L, int index, const char* expected);
std::string checkText(lua_State* L, int index);
float checkNumber(lua_State* L, int index);

// Replaces the table on top of the stack with one that shows the same content but cannot be changed. The error says
// what cannot be changed, such as "string", or names the variable for the table of globals.
void makeReadOnly(lua_State* L, const char* name);
// Whether the names of engine members and callbacks, which scripts cannot use for their own fields.
bool isReservedName(std::string_view name);
// Adds the functions that are listed in the reference to the table on top of the stack.
void addBuiltInFunctions(lua_State* L, std::string_view owner);

}  // namespace mutt::husky
