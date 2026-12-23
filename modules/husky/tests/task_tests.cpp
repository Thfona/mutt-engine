#include <format>

#include "mutt/corgi/scene.h"
#include "script_fixture.h"

using namespace mutt;
using namespace mutt::husky::test;

namespace {

// Frames of a length that floating point holds exactly.
constexpr float quarter = 0.25f;

void frames(Scene& scene, int count, float delta = quarter) {
    for (int i = 0; i < count; ++i) {
        scene.frame(delta);
    }
}

void pausedFrame(Scene& scene, float delta = quarter) {
    corgi::FrameTime time;
    time.unscaledDelta = delta;
    time.paused = true;
    for (const Phase phase : {Phase::Input, Phase::Start, Phase::Update, Phase::Structure}) {
        scene.world->runPhase(phase, time);
    }
}

}  // namespace

TEST_CASE("a task runs until its first wait, and continues after the time has passed") {
    Scene scene(Files{{"a.lua", R"(
        local A = {}
        function A:OnStart()
            self.task = self:start(function(me)
                print("begin", me == self)
                Wait.seconds(1)
                print("end")
            end)
            print("started", self.task:isRunning())
        end
        function A:OnUpdate() print("update", self.task:isRunning()) end
        return A)"}});
    scene.script(scene.object("a"), "res://a.lua");

    frames(scene, 1);  // creates it
    frames(scene, 1);
    CHECK(scene.printed() == Lines{"begin\ttrue", "started\ttrue", "update\ttrue"});
    frames(scene, 3);
    CHECK(scene.printed() == Lines{"update\ttrue", "update\ttrue", "update\ttrue"});
    frames(scene, 2);
    CHECK(scene.printed() == Lines{"update\ttrue", "end", "update\tfalse"});
}

TEST_CASE("a pause stops tasks and keeps the remaining time, except for real time") {
    Scene scene(Files{{"a.lua", R"(
        local A = {}
        function A:OnStart()
            self:start(function() Wait.seconds(0.5) print("game time") end)
            self:start(function() Wait.unscaledSeconds(0.5) print("real time") end)
            self:start(function() Wait.frame() print("frame") end)
        end
        return A)"}});
    GameObject& object = scene.object("a");
    scene.script(object, "res://a.lua");
    frames(scene, 2);

    SECTION("for most objects") {
        pausedFrame(scene);
        CHECK(scene.printed().empty());
        pausedFrame(scene);
        CHECK(scene.printed() == Lines{"real time"});
        frames(scene, 1);
        CHECK(scene.printed() == Lines{"frame"});
        frames(scene, 1);
        CHECK(scene.printed() == Lines{"game time"});
    }
    SECTION("but not for objects that run while paused") {
        object.setRunWhilePaused(true);
        pausedFrame(scene);
        CHECK(scene.printed() == Lines{"frame"});
        pausedFrame(scene);
        CHECK(scene.printed() == Lines{"game time", "real time"});
    }
}

TEST_CASE("tasks stand still while their script is disabled") {
    Scene scene(Files{{"a.lua", R"(
        local A = {}
        function A:OnStart()
            self:after(0.5, function() print("after") end)
            self:start(function() print(Wait.event(self.gameObject, "Bang").power) end)
        end
        return A)"}});
    auto& script = scene.script(scene.object("a"), "res://a.lua");
    frames(scene, 3);
    script.setEnabled(false);
    frames(scene, 5);
    CHECK(scene.printed().empty());

    script.setEnabled(true);
    frames(scene, 1);
    CHECK(scene.printed() == Lines{"after"});
    script.gameObject().events().emit(Bang{.power = 2.0f});
    CHECK(scene.printed() == Lines{"2.0"});
}

TEST_CASE("an event that arrives during a pause continues the task afterwards") {
    Scene scene(Files{{"a.lua", R"(
        local A = {}
        function A:OnStart()
            self:start(function() print(Wait.event(World, "Bang").power) end)
        end
        return A)"}});
    scene.script(scene.object("a"), "res://a.lua");
    frames(scene, 2);

    pausedFrame(scene);
    scene.world->events().emit(Bang{.power = 3.0f});
    scene.world->events().emit(Bang{.power = 4.0f});
    CHECK(scene.printed().empty());
    frames(scene, 1);
    CHECK(scene.printed() == Lines{"3.0"});
    frames(scene, 2);
    CHECK(scene.printed().empty());
}

TEST_CASE("a waiting task continues as soon as its event is delivered") {
    Scene scene(Files{{"a.lua", R"(
        local A = {}
        World.defineEvent("Opened", {"by"})
        function A:OnStart()
            self:start(function()
                while true do
                    print("opened by " .. Wait.event(self.gameObject, "Opened").by)
                end
            end)
            self.gameObject:emit("Opened", {by = "one"})
            print("sent")
            self.gameObject:emit("Opened", {by = "two"})
        end
        return A)"}});
    scene.script(scene.object("a"), "res://a.lua");
    frames(scene, 2);
    CHECK(scene.printed() == Lines{"opened by one", "sent", "opened by two"});
}

TEST_CASE("a repeating timer has the same count at every frame rate") {
    const int rate = GENERATE(3, 30, 60, 144);
    CAPTURE(rate);
    Scene scene(Files{{"a.lua", R"(
        local A = {count = 0}
        function A:OnStart()
            self:every(0.1, function(me) me.count = me.count + 1 end)
        end
        function A:OnDisable() print(self.count) end
        return A)"}});
    auto& script = scene.script(scene.object("a"), "res://a.lua");
    const float delta = 1.0f / static_cast<float>(rate);
    frames(scene, 2, delta);

    frames(scene, rate * 10, delta);

    script.setEnabled(false);
    CHECK(scene.printed() == Lines{"100"});
}

TEST_CASE("a timer that is cancelled in its own function does not run again") {
    Scene scene(Files{{"a.lua", R"(
        local A = {}
        function A:OnStart()
            self.timer = self:every(0.25, function()
                print("tick")
                self.timer:cancel()
                print(self.timer:isRunning())
            end)
            local never = self:after(0.25, function() print("never") end)
            never:cancel()
            never:cancel()
        end
        return A)"}});
    scene.script(scene.object("a"), "res://a.lua");
    frames(scene, 2);
    frames(scene, 1, 2.0f);
    frames(scene, 2);
    CHECK(scene.printed() == Lines{"tick", "false"});
}

TEST_CASE("cancelling a waiting task closes its variables") {
    Scene scene(Files{{"a.lua", R"(
        local A = {}
        function A:OnStart()
            local task = self:start(function()
                local guard <close> = setmetatable({}, {__close = function() print("closed") end})
                Wait.condition(function() return false end)
                print("never")
            end)
            task:cancel()
            print(task:isRunning())
        end
        return A)"}});
    scene.script(scene.object("a"), "res://a.lua");
    frames(scene, 4);
    CHECK(scene.printed() == Lines{"closed", "false"});
}

TEST_CASE("destroying a script or its object ends its tasks") {
    const bool wholeObject = GENERATE(true, false);
    Scene scene(Files{{"a.lua", R"(
        local A = {}
        function A:OnStart()
            self:every(0.25, function() print("tick") end)
            self:start(function() while true do Wait.frame() print("frame") end end)
        end
        return A)"}});
    GameObject& object = scene.object("a");
    auto& script = scene.script(object, "res://a.lua");
    frames(scene, 3);
    CHECK(scene.printed() == Lines{"tick", "frame"});

    if (wholeObject) {
        object.destroy();
    } else {
        REQUIRE(script.destroy().ok());
    }
    frames(scene, 3);
    CHECK(scene.printed().empty());
}

TEST_CASE("loading a script again ends the tasks of the old version") {
    Scene scene(Files{{"a.lua", R"(
        local A = {}
        function A:OnStart() self:every(0.25, function() print("old") end) end
        return A)"}});
    scene.script(scene.object("a"), "res://a.lua");
    frames(scene, 3);
    CHECK(scene.printed() == Lines{"old"});

    REQUIRE(scene.files.writeAtomic((scene.root / "a.lua").generic_string(), "return {}").ok());
    REQUIRE(scene.assets->reload("res://a.lua").ok());
    const std::vector<std::string> changed{"res://a.lua"};
    REQUIRE(scene.world->service<husky::ScriptService>()->reload(changed));
    scene.log->clear();
    frames(scene, 3);
    CHECK(scene.printed().empty());
}

TEST_CASE("tasks that wait for a fixed step continue once in the next one") {
    Scene scene(Files{{"a.lua", R"(
        local A = {}
        function A:OnStart()
            self:start(function()
                for i = 1, 2 do Wait.fixedStep() print("task") end
            end)
        end
        function A:OnFixedUpdate() print("fixed") end
        return A)"}});
    scene.script(scene.object("a"), "res://a.lua");
    frames(scene, 4);
    CHECK(scene.printed() == Lines{"fixed", "task", "fixed", "task", "fixed"});
}

TEST_CASE("a condition is checked once per frame") {
    Scene scene(Files{{"a.lua", R"(
        local A = {}
        function A:OnStart()
            local checks = 0
            self:start(function()
                Wait.condition(function() checks = checks + 1 return checks == 3 end)
                print(checks)
            end)
        end
        return A)"}});
    scene.script(scene.object("a"), "res://a.lua");
    frames(scene, 3);
    CHECK(scene.printed().empty());
    frames(scene, 1);
    CHECK(scene.printed() == Lines{"3"});
}

TEST_CASE("an error ends only its own task and names where the task was started") {
    Scene scene(Files{{"a.lua", R"(local A = {}
function A:OnStart()
    self:start(function()
        Wait.frame()
        error("oops")
    end)
    self:start(function() Wait.frame() print("fine") end)
end
return A)"}});
    scene.script(scene.object("a"), "res://a.lua");
    frames(scene, 5);
    const Lines lines = scene.printed();
    REQUIRE(lines.size() == 2);
    CHECK_THAT(lines[0], ContainsSubstring("res://a.lua:5: oops"));
    CHECK_THAT(lines[0], ContainsSubstring("started at res://a.lua:3"));
    CHECK_THAT(lines[0], ContainsSubstring("stack traceback:"));
    CHECK(lines[1] == "fine");
}

TEST_CASE("the functions of Wait only work directly in a task") {
    Scene scene(Files{{"a.lua", R"(
        local A = {}
        function A:OnStart()
            self:subscribe("Bang", function() Wait.frame() end)
            self:start(function()
                print(pcall(Wait.seconds, -1))
                print(pcall(Wait.seconds, "x"))
                print(pcall(coroutine.wrap(function() Wait.frame() end)))
                print(pcall(Wait.event, self.gameObject, "Unknown"))
                self.gameObject:emit("Bang", {})
                Wait.frame()
                coroutine.yield()
            end)
        end
        return A)"}});
    CHECK_THAT(scene.errorOf("Wait.frame()"), ContainsSubstring("Wait.frame only works in a task"));
    scene.script(scene.object("a"), "res://a.lua");
    frames(scene, 2);
    const Lines lines = scene.printed();
    REQUIRE(lines.size() == 5);
    CHECK_THAT(lines[0], ContainsSubstring("cannot be negative"));
    CHECK_THAT(lines[1], ContainsSubstring("expected a number of seconds, but got text"));
    CHECK_THAT(lines[2], ContainsSubstring("only works in a task"));
    CHECK_THAT(lines[3], ContainsSubstring("Unknown"));
    CHECK_THAT(lines[4], ContainsSubstring("cannot be used here"));
    frames(scene, 1);
    const Lines later = scene.printed();
    REQUIRE(later.size() == 1);
    CHECK_THAT(later[0], ContainsSubstring("not with coroutine.yield"));
}

#if MUTT_DEV
TEST_CASE("a task that never waits is stopped") {
    Scene scene(Files{{"a.lua", R"(
        local A = {}
        function A:OnStart()
            self:start(function() while true do end end)
            print("goes on")
        end
        return A)"}});
    scene.world->service<husky::ScriptService>()->setTimeLimit(std::chrono::milliseconds(20));
    scene.script(scene.object("a"), "res://a.lua");
    frames(scene, 2);
    const Lines lines = scene.printed();
    REQUIRE_FALSE(lines.empty());
    CHECK_THAT(lines[0], ContainsSubstring("ran for longer than"));
}
#endif
