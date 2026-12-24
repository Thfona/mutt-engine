#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "mutt/corgi/events.h"
#include "runtime.h"

namespace mutt::husky {

// What self:start, self:after, and self:every return.
struct Task {
    enum class Wait { None, Seconds, UnscaledSeconds, Frame, FixedStep, Event, Condition };

    Handle<corgi::Component> script;
    std::weak_ptr<const void> lifetime;  // of the script
    std::string origin;                  // where it was started, for messages
    bool ended = false;

    // The coroutine. Empty for a repeating timer.
    LuaRef keepThread;
    lua_State* thread = nullptr;

    // Of a repeating timer.
    LuaRef function;
    double interval = 0.0;

    Wait wait = Wait::None;
    double remaining = 0.0;    // seconds
    std::uint64_t since = 0;   // the frame or fixed step in which the wait began. It does not count itself
    LuaRef condition;
    corgi::Subscription subscription;
    LuaRef event;  // that has arrived, but cannot be used yet
};

// The coroutines and timers of scripts. See docs/specs/husky.md §6.4.
class Tasks {
public:
    explicit Tasks(Runtime& runtime) : runtime_(runtime) {}

    // The function is on top of the stack, and is popped. Runs it until its first wait.
    std::shared_ptr<Task> start(lua_State* L, Script& script);
    std::shared_ptr<Task> after(lua_State* L, Script& script, double seconds);
    std::shared_ptr<Task> every(lua_State* L, Script& script, double seconds);
    void cancel(Task& task);

    // The task that is running this coroutine. Throws if there is none, or if it cannot stop here.
    Task& current(lua_State* L, const char* function) const;
    // Begins a wait of the current task. The caller yields.
    void wait(Task& task, Task::Wait wait);
    // For a method that hands its result to a function. The caller then waits like for an event.
    std::shared_ptr<collie::Callback> callbackForCurrent();
    void waitForEvent(Task& task, corgi::EventChannel& channel, const std::string& event);

    void beginFrame() { ++frame_; }
    void runFixedStep();
    void runFrame(const corgi::FrameTime& time);

private:
    std::shared_ptr<Task> make(lua_State* L, Script& script);
    // Continues with the values that `arguments` pushes, until the next wait or the end.
    template <class Push>
    void resume(const std::shared_ptr<Task>& task, Push&& arguments);
    void resume(const std::shared_ptr<Task>& task);
    void end(Task& task);
    // What the task waits for is there. It may have to wait until the script runs again.
    void arrive(const std::shared_ptr<Task>& task, const collie::Var& result);
    void deliver(const std::shared_ptr<Task>& task);
    void advance(const std::shared_ptr<Task>& task, const corgi::FrameTime& time);
    void repeat(const std::shared_ptr<Task>& task, double seconds);
    // nullptr if the task has ended, or if its script does not run now.
    const Script* runningScript(Task& task);
    bool isStopped(const Script& script) const;
    // Calls the function for each task, but not for those that begin meanwhile. Then forgets those that have ended.
    template <class Function>
    void forEach(Function&& function);

    Runtime& runtime_;
    std::vector<std::shared_ptr<Task>> tasks_;
    std::shared_ptr<Task> running_;  // the innermost
    std::uint64_t frame_ = 1;
    std::uint64_t fixedStep_ = 1;
};

}  // namespace mutt::husky
