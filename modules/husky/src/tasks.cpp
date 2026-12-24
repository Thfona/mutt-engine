#include "tasks.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <new>
#include <utility>

#include "mutt/beagle/log.h"
#include "mutt/beagle/profiler.h"

namespace mutt::husky {
namespace {

constexpr const char* taskType = "Task";
// The lengths of frames are rounded, so their sum can miss the end of a wait by a little.
constexpr double rounding = 1e-5;

double checkSeconds(lua_State* L, int index) {
    if (lua_type(L, index) != LUA_TNUMBER) {
        wrongArgument(L, index, "a number of seconds");
    }
    const double seconds = lua_tonumber(L, index);
    if (!(seconds >= 0.0) || !std::isfinite(seconds)) {
        throw ScriptError{"a time cannot be negative"};
    }
    return seconds;
}

void checkFunction(lua_State* L, int index) {
    if (!lua_isfunction(L, index)) {
        wrongArgument(L, index, "a function");
    }
}

}  // namespace

// --- Beginning and ending ----------------------------------------------------------------------------------------

std::shared_ptr<Task> Tasks::make(lua_State* L, Script& script) {
    if (script.isDestroyed()) {
        throw ScriptError{"a script that is being destroyed cannot start a task"};
    }
    auto task = std::make_shared<Task>();
    task->script = script.handle();
    task->lifetime = script.lifetime();
    luaL_where(L, 1);
    task->origin = lua_tostring(L, -1);
    lua_pop(L, 1);
    if (task->origin.ends_with(": ")) {
        task->origin.resize(task->origin.size() - 2);
    }
    return task;
}

std::shared_ptr<Task> Tasks::start(lua_State* L, Script& script) {
    auto task = make(L, script);
    task->thread = lua_newthread(L);
    task->keepThread = runtime_.keep(L);
    lua_xmove(L, task->thread, 1);
    tasks_.push_back(task);
    resume(task, [&](lua_State* state) {
        Runtime::pushInstance(state, script);
        return 1;
    });
    return task;
}

std::shared_ptr<Task> Tasks::after(lua_State* L, Script& script, double seconds) {
    auto task = make(L, script);
    task->thread = lua_newthread(L);
    task->keepThread = runtime_.keep(L);
    lua_xmove(L, task->thread, 1);
    task->remaining = seconds;
    wait(*task, Task::Wait::Seconds);
    tasks_.push_back(task);
    return task;
}

std::shared_ptr<Task> Tasks::every(lua_State* L, Script& script, double seconds) {
    auto task = make(L, script);
    task->function = runtime_.keep(L);
    task->interval = task->remaining = seconds;
    wait(*task, Task::Wait::Seconds);
    tasks_.push_back(task);
    return task;
}

void Tasks::cancel(Task& task) {
    task.ended = true;
    task.subscription.cancel();
    // One that is running goes on until its next wait.
    if (task.thread && lua_status(task.thread) == LUA_YIELD) {
        end(task);
    }
}

void Tasks::end(Task& task) {
    task.ended = true;
    task.wait = Task::Wait::None;
    task.subscription.cancel();
    if (task.thread) {
        // Runs what is left to do for variables that are declared with <close>.
        const Runtime::CallScope scope(runtime_);
        const bool failed = lua_status(task.thread) != LUA_OK && lua_status(task.thread) != LUA_YIELD;
        if (lua_closethread(task.thread, runtime_.currentState()) != LUA_OK && !failed) {
            const char* text = lua_tostring(task.thread, -1);
            runtime_.report(text ? text : "unknown error");
        }
        task.thread = nullptr;
    }
    task.keepThread = {};
    task.function = {};
    task.condition = {};
    task.event = {};
}

// --- Continuing --------------------------------------------------------------------------------------------------

void Tasks::resume(const std::shared_ptr<Task>& task) {
    resume(task, [](lua_State*) { return 0; });
}

template <class Push>
void Tasks::resume(const std::shared_ptr<Task>& task, Push&& arguments) {
    // Released if the task waits for something else.
    task->condition = {};
    task->subscription.cancel();
    task->wait = Task::Wait::None;
    lua_State* thread = task->thread;
    int count = 0;
    // Making the values can fail, for example without memory.
    if (!runtime_.run([&](lua_State* L) {
            count = arguments(L);
            if (!lua_checkstack(thread, count + LUA_MINSTACK)) {
                throw ScriptError{"stack overflow"};
            }
            lua_xmove(L, thread, count);
        })) {
        end(*task);
        return;
    }
    int results = 0;
    const int status = [&] {
        MUTT_PROFILE_SCOPE_AS(Script, task->origin + ": task");
        const Runtime::CallScope scope(runtime_);
        const Runtime::ScriptScope script(runtime_, static_cast<const Script*>(runtime_.world().find(task->script)));
        const auto before = std::exchange(running_, task);
        const int code = lua_resume(thread, runtime_.currentState(), count, &results);
        running_ = before;
        return code;
    }();
    if (status == LUA_YIELD && !task->ended) {
        lua_pop(thread, results);
        if (task->wait != Task::Wait::None) {
            return;
        }
        runtime_.report(std::format("{}: a task can only stop with the functions of Wait, not with coroutine.yield",
                                    task->origin));
    } else if (status != LUA_OK && status != LUA_YIELD) {
        std::string error;
        runtime_.run([&](lua_State* L) {
            lua_pushvalue(thread, -1);
            lua_xmove(thread, L, 1);
            const char* message = luaL_tolstring(L, -1, nullptr);
            luaL_traceback(L, thread, message, 0);
            error = lua_tostring(L, -1);
        });
        const std::size_t trace = error.find("\nstack traceback:");
        error.insert(std::min(trace, error.size()), "\nin a task that was started at " + task->origin);
        runtime_.report(error);
    }
    end(*task);
}

Task& Tasks::current(lua_State* L, const char* function) const {
    if (!running_ || running_->thread != L) {
        throw ScriptError{std::format("{} only works in a task. Start one with self:start(function() ... end)", function)};
    }
    if (!lua_isyieldable(L)) {
        throw ScriptError{std::format("{} cannot be used here, because the engine waits for this function", function)};
    }
    return *running_;
}

void Tasks::wait(Task& task, Task::Wait wait) {
    task.wait = wait;
    if (wait == Task::Wait::FixedStep) {
        task.since = runtime_.world().currentPhase() == corgi::Phase::FixedUpdate ? fixedStep_ : fixedStep_ - 1;
    } else {
        task.since = frame_;
    }
}

void Tasks::waitForEvent(Task& task, corgi::EventChannel& channel, const std::string& event) {
    auto* script = static_cast<Script*>(runtime_.world().find(task.script));
    const std::weak_ptr<Task> weak = running_;
    auto subscription = channel.subscribe(*script, event, [this, weak](const collie::VarStruct& fields) {
        if (const auto waiting = weak.lock()) {
            arrive(waiting, fields);
        }
    });
    if (!subscription) {
        throw ScriptError{subscription.error().text()};
    }
    task.subscription = std::move(subscription).value();
    wait(task, Task::Wait::Event);
}

void Tasks::arrive(const std::shared_ptr<Task>& task, const collie::Var& result) {
    if (task->ended || task->wait != Task::Wait::Event || task->event) {
        return;
    }
    task->subscription.cancel();
    runtime_.run([&](lua_State* L) {
        runtime_.push(L, result);
        task->event = runtime_.keep(L);
    });
    if (runningScript(*task) && task->event) {
        deliver(task);
    }
}

std::shared_ptr<collie::Callback> Tasks::callbackForCurrent() {
    class Arrival final : public collie::Callback {
    public:
        Arrival(Tasks& tasks, std::weak_ptr<Task> task) : tasks_(tasks), task_(std::move(task)) {}
        void call(collie::ComponentRef, const collie::VarList& arguments) const override {
            if (const auto task = task_.lock()) {
                tasks_.arrive(task, arguments.empty() ? collie::Var() : arguments.front());
            }
        }

    private:
        Tasks& tasks_;
        std::weak_ptr<Task> task_;
    };
    return std::make_shared<Arrival>(*this, running_);
}

void Tasks::deliver(const std::shared_ptr<Task>& task) {
    const LuaRef event = std::exchange(task->event, {});
    resume(task, [&](lua_State* L) {
        event.push(L);
        return 1;
    });
}

// --- Time --------------------------------------------------------------------------------------------------------

bool Tasks::isStopped(const Script& script) const {
    return runtime_.world().frameTime().paused && !script.gameObject().runsWhilePaused();
}

const Script* Tasks::runningScript(Task& task) {
    if (task.ended) {
        return nullptr;
    }
    const auto* script = static_cast<const Script*>(runtime_.world().find(task.script));
    if (!script || task.lifetime.expired()) {
        end(task);
        return nullptr;
    }
    // A pause does not stop real time.
    return script->isActive() && (task.wait == Task::Wait::UnscaledSeconds || !isStopped(*script)) ? script : nullptr;
}

template <class Function>
void Tasks::forEach(Function&& function) {
    for (std::size_t i = 0, count = tasks_.size(); i < count; ++i) {
        const std::shared_ptr<Task> task = tasks_[i];  // the list can grow
        function(task);
    }
    std::erase_if(tasks_, [](const auto& task) { return task->ended; });
}

void Tasks::runFixedStep() {
    forEach([&](const std::shared_ptr<Task>& task) {
        if (task->wait == Task::Wait::FixedStep && task->since < fixedStep_ && runningScript(*task)) {
            resume(task);
        }
    });
    ++fixedStep_;
}

void Tasks::runFrame(const corgi::FrameTime& time) {
    forEach([&](const std::shared_ptr<Task>& task) {
        if (runningScript(*task) && task->since < frame_) {
            advance(task, time);
        }
    });
}

void Tasks::advance(const std::shared_ptr<Task>& task, const corgi::FrameTime& time) {
    const auto& object = runtime_.world().find(task->script)->gameObject();
    switch (task->wait) {
        case Task::Wait::Seconds:
        case Task::Wait::UnscaledSeconds: {
            const double passed = static_cast<double>(task->wait == Task::Wait::Seconds ? time.deltaFor(object)
                                                                                        : time.unscaledDelta);
            if (task->interval > 0.0) {
                repeat(task, passed);
                return;
            }
            task->remaining -= passed;
            if (task->remaining > rounding) {
                return;
            }
            if (lua_status(task->thread) == LUA_YIELD) {
                resume(task);
            } else {  // self:after
                resume(task, [&](lua_State* L) {
                    Runtime::pushInstance(L, static_cast<const Script&>(*runtime_.world().find(task->script)));
                    return 1;
                });
            }
            return;
        }
        case Task::Wait::Frame: resume(task); return;
        case Task::Wait::Condition: {
            bool holds = false;
            MUTT_PROFILE_SCOPE_AS(Script, placeOf(runtime_.currentState(), task->condition));
            const bool worked = runtime_.run([&](lua_State* L) {
                task->condition.push(L);
                lua_call(L, 0, 1);
                holds = lua_toboolean(L, -1) != 0;
            });
            if (!worked) {
                end(*task);
            } else if (holds && !task->ended) {
                resume(task);
            }
            return;
        }
        case Task::Wait::Event:
            // It arrived while the script did not run.
            if (task->event) {
                deliver(task);
            }
            return;
        case Task::Wait::FixedStep:
        case Task::Wait::None: return;
    }
}

void Tasks::repeat(const std::shared_ptr<Task>& task, double seconds) {
    task->remaining -= seconds;
    while (task->remaining <= rounding && runningScript(*task)) {
        task->remaining += task->interval;
        MUTT_PROFILE_SCOPE_AS(Script, placeOf(runtime_.currentState(), task->function));
        const Runtime::ScriptScope scope(runtime_, static_cast<const Script*>(runtime_.world().find(task->script)));
        // An error is reported every time, like one in OnUpdate.
        runtime_.run([&](lua_State* L) {
            task->function.push(L);
            Runtime::pushInstance(L, static_cast<const Script&>(*runtime_.world().find(task->script)));
            lua_call(L, 1, 0);
        });
    }
}

// --- Lua ---------------------------------------------------------------------------------------------------------

namespace {

int pushTask(lua_State* L, std::shared_ptr<Task> task) {
    new (lua_newuserdatauv(L, sizeof(std::shared_ptr<Task>), 0)) std::shared_ptr<Task>(std::move(task));
    luaL_setmetatable(L, taskType);
    return 1;
}

Task& checkTask(lua_State* L) {
    auto* task = static_cast<std::shared_ptr<Task>*>(luaL_testudata(L, 1, taskType));
    if (!task) {
        wrongArgument(L, 1, "a task");
    }
    return **task;
}

int freeTask(lua_State* L) {
    std::destroy_at(static_cast<std::shared_ptr<Task>*>(lua_touserdata(L, 1)));
    return 0;
}

int waitSeconds(Runtime& runtime, lua_State* L, Task::Wait wait, const char* name) {
    Task& task = runtime.tasks().current(L, name);
    task.remaining = checkSeconds(L, 1);
    runtime.tasks().wait(task, wait);
    return lua_yield(L, 0);
}

int waitSimply(Runtime& runtime, lua_State* L, Task::Wait wait, const char* name) {
    runtime.tasks().wait(runtime.tasks().current(L, name), wait);
    return lua_yield(L, 0);
}

}  // namespace

int startTask(Runtime& runtime, lua_State* L) {
    Script& script = runtime.checkScript(L, 1);
    checkFunction(L, 2);
    lua_pushvalue(L, 2);
    return pushTask(L, runtime.tasks().start(L, script));
}

int startAfter(Runtime& runtime, lua_State* L) {
    Script& script = runtime.checkScript(L, 1);
    const double seconds = checkSeconds(L, 2);
    checkFunction(L, 3);
    lua_pushvalue(L, 3);
    return pushTask(L, runtime.tasks().after(L, script, seconds));
}

int startEvery(Runtime& runtime, lua_State* L) {
    Script& script = runtime.checkScript(L, 1);
    const double seconds = checkSeconds(L, 2);
    if (seconds < 0.001) {
        throw ScriptError{"every needs at least 0.001 seconds between two calls"};
    }
    checkFunction(L, 3);
    lua_pushvalue(L, 3);
    return pushTask(L, runtime.tasks().every(L, script, seconds));
}

int cancelTask(Runtime& runtime, lua_State* L) {
    runtime.tasks().cancel(checkTask(L));
    return 0;
}

int isTaskRunning(Runtime& runtime, lua_State* L) {
    const Task& task = checkTask(L);
    lua_pushboolean(L, !task.ended && runtime.world().find(task.script) && !task.lifetime.expired());
    return 1;
}

int waitForSeconds(Runtime& runtime, lua_State* L) {
    return waitSeconds(runtime, L, Task::Wait::Seconds, "Wait.seconds");
}

int waitForUnscaledSeconds(Runtime& runtime, lua_State* L) {
    return waitSeconds(runtime, L, Task::Wait::UnscaledSeconds, "Wait.unscaledSeconds");
}

int waitForFrame(Runtime& runtime, lua_State* L) { return waitSimply(runtime, L, Task::Wait::Frame, "Wait.frame"); }

int waitForFixedStep(Runtime& runtime, lua_State* L) {
    return waitSimply(runtime, L, Task::Wait::FixedStep, "Wait.fixedStep");
}

int waitForEvent(Runtime& runtime, lua_State* L) {
    Task& task = runtime.tasks().current(L, "Wait.event");
    lua_getglobal(L, "World");
    const bool world = lua_rawequal(L, 1, -1) != 0;
    corgi::EventChannel& channel = world ? runtime.world().events() : runtime.checkOwner(L, 1).events();
    runtime.tasks().waitForEvent(task, channel, checkText(L, 2));
    return lua_yield(L, 0);
}

int waitForCondition(Runtime& runtime, lua_State* L) {
    Task& task = runtime.tasks().current(L, "Wait.condition");
    checkFunction(L, 1);
    lua_pushvalue(L, 1);
    lua_call(L, 0, 1);
    if (lua_toboolean(L, -1)) {
        return 0;
    }
    lua_pushvalue(L, 1);
    task.condition = runtime.keep(L);
    runtime.tasks().wait(task, Task::Wait::Condition);
    return lua_yield(L, 0);
}

void addTaskType(lua_State* L) {
    luaL_newmetatable(L, taskType);
    lua_newtable(L);
    addBuiltInFunctions(L, taskType);
    lua_setfield(L, -2, "__index");
    lua_pushcfunction(L, freeTask);
    lua_setfield(L, -2, "__gc");
    lua_pushboolean(L, false);
    lua_setfield(L, -2, "__metatable");
    lua_pop(L, 1);
}

}  // namespace mutt::husky
