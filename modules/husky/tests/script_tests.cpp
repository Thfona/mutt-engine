#include <stdexcept>
#include <thread>

#include "script_fixture.h"

using namespace mutt;
using namespace mutt::husky;
using namespace mutt::husky::test;

namespace {

const char* const recorder = R"lua(
local Recorder = {}
for _, name in ipairs({"OnCreate", "OnEnable", "OnStart", "OnFixedUpdate", "OnUpdate", "OnDisable", "OnDestroy"}) do
    Recorder[name] = function(self) print(self.gameObject.name .. " " .. name) end
end
return Recorder
)lua";

const char* const counter = R"lua(
local Counter = {}
function Counter:OnCreate() self.count = 0 end
function Counter:OnUpdate(dt) self:add(1) end
function Counter:add(amount) self.count = self.count + amount end
return Counter
)lua";

}  // namespace

TEST_CASE("a script receives every callback in the documented order") {
    Scene scene(Files{{"recorder.lua", recorder}});
    GameObject& object = scene.object("A");
    scene.script(object, "res://recorder.lua");
    scene.frame();
    CHECK(scene.printed() == Lines{"A OnCreate", "A OnEnable"});
    scene.frame();
    CHECK(scene.printed() == Lines{"A OnStart", "A OnFixedUpdate", "A OnUpdate"});
    object.setActive(false);
    CHECK(scene.printed() == Lines{"A OnDisable"});
    scene.frame();
    CHECK(scene.printed().empty());
    object.setActive(true);
    scene.frame();
    CHECK(scene.printed() == Lines{"A OnEnable", "A OnFixedUpdate", "A OnUpdate"});
    object.destroy();
    scene.frame();
    CHECK(scene.printed() == Lines{"A OnDisable", "A OnDestroy"});
}

TEST_CASE("only callbacks that exist are called") {
    Scene scene(Files{{"counter.lua", counter}, {"empty.lua", "return {}"}});
    scene.script(scene.object("A"), "res://counter.lua");
    scene.script(scene.object("B"), "res://empty.lua");
    scene.frame();
    scene.frame();
    CHECK(scene.log->errorCount() == 0);
}

TEST_CASE("update callbacks receive the time") {
    Scene scene(Files{{"time.lua", R"lua(
        local T = {}
        function T:OnUpdate(dt) print("update", dt) end
        function T:OnFixedUpdate(dt) print("fixed", dt) end
        return T)lua"}});
    scene.script(scene.object("A"), "res://time.lua");
    scene.frame();
    corgi::FrameTime time;
    time.delta = 0.25f;
    time.fixedDelta = 0.5f;
    scene.world->runPhase(Phase::Start, time);
    scene.world->runPhase(Phase::FixedUpdate, time);
    scene.world->runPhase(Phase::Update, time);
    CHECK(scene.printed() == Lines{"fixed\t0.5", "update\t0.25"});
}

TEST_CASE("two objects with the same script keep separate state and run the file once") {
    Scene scene(Files{{"counter.lua", std::string("print('file runs')\n") + counter}});
    GameObject& a = scene.object("A");
    GameObject& b = scene.object("B");
    scene.script(a, "res://counter.lua");
    scene.script(b, "res://counter.lua");
    scene.frame();
    CHECK(scene.printed() == Lines{"file runs"});
    scene.run("Scene.find('A'):getScript('res://counter.lua'):add(10)");
    scene.frame();
    scene.run(R"lua(
        print(Scene.find("A"):getScript("res://counter.lua").count)
        print(Scene.find("B"):getScript("res://counter.lua").count))lua");
    CHECK(scene.printed() == Lines{"11", "1"});
}

TEST_CASE("one script calls another on the same object") {
    Scene scene(Files{{"counter.lua", counter}, {"user.lua", R"lua(
        local User = {}
        function User:OnStart()
            local counter = self:getScript("res://counter.lua")
            counter:add(5)
            print(counter.count, self:getScript("res://missing.lua"))
        end
        return User)lua"}});
    GameObject& object = scene.object("A");
    scene.script(object, "res://user.lua");
    scene.script(object, "res://counter.lua");
    scene.frame();
    scene.frame();
    CHECK(scene.printed() == Lines{"5\tnil"});
}

TEST_CASE("scripts run in the order of their executionOrder") {
    const auto script = [](const char* order, const char* name) {
        return std::string("local S = {executionOrder = ") + order + "}\nfunction S:OnUpdate() print('" + name +
               "') end\nreturn S";
    };
    Scene scene(Files{{"late.lua", script("5", "late")}, {"early.lua", script("-5", "early")}, {"bad.lua", script("1.5", "bad")}});
    GameObject& object = scene.object("A");
    scene.script(object, "res://late.lua");
    scene.script(object, "res://early.lua");
    scene.script(object, "res://bad.lua");
    scene.frame();
    CHECK_THAT(scene.printed().at(0), ContainsSubstring("executionOrder must be a whole number"));
    scene.frame();
    CHECK(scene.printed() == Lines{"early", "late"});
}

TEST_CASE("an error reports its file, line, and trace, and other scripts continue") {
    Scene scene(Files{{"broken.lua", R"lua(local Broken = {}
local function helper(value)
    return value.missing.field
end
function Broken:OnUpdate()
    helper({})
end
return Broken)lua"},
                 {"counter.lua", counter}});
    scene.script(scene.object("Broken"), "res://broken.lua");
    scene.script(scene.object("Good"), "res://counter.lua");
    scene.frame();
    for (int i = 0; i < 5; ++i) {
        scene.frame();
    }
    CHECK(scene.log->errorCount() == 1);  // later ones are summarized
    const std::string message = scene.printed().at(0);
    CHECK_THAT(message, ContainsSubstring("res://broken.lua:3: attempt to index a nil value (field 'missing')"));
    CHECK_THAT(message, ContainsSubstring("stack traceback:"));
    CHECK_THAT(message, ContainsSubstring("res://broken.lua:6: in"));
    CHECK_THAT(message, !ContainsSubstring("[C]"));
    scene.run("print(Scene.find('Good'):getScript('res://counter.lua').count)");
    CHECK(scene.printed() == Lines{"5"});
}

TEST_CASE("a script that does not load leaves its component idle and is reported once") {
    const auto [file, message] = GENERATE(table<std::string, std::string>({
        {"local x = = 1", "res://bad.lua:1:"},
        {"error('no')", "res://bad.lua:1: no"},
        {"return 5", "must return a table, but this one returned a number"},
        {"local x = 1", "must return a table"},
        {"return {gameObject = 1}", "\"gameObject\" is reserved"},
        {"return {start = function() end}", "\"start\" is reserved"},
        {"return {OnUpdate = 5}", "OnUpdate must be a function"},
    }));
    Scene scene(Files{{"bad.lua", file}});
    scene.script(scene.object("A"), "res://bad.lua");
    scene.script(scene.object("B"), "res://bad.lua");
    scene.frame();
    scene.frame();
    REQUIRE(scene.log->errorCount() == 1);
    CHECK_THAT(scene.printed().at(0), ContainsSubstring(message));
}

TEST_CASE("a missing script file leaves its component idle") {
    Scene scene;
    scene.script(scene.object("A"), "res://nowhere.lua");
    scene.frame();
    scene.frame();
    CHECK(scene.log->errorCount() == 1);
}

TEST_CASE("the script of a running component cannot be replaced") {
    Scene scene(Files{{"counter.lua", counter}, {"empty.lua", "return {}"}});
    Script& script = scene.script(scene.object("A"), "res://counter.lua");
    scene.frame();
    CHECK_FALSE(script.setScript(scene.assets->load<ScriptAsset>("res://empty.lua")).ok());
    CHECK(script.setScript(script.script()).ok());
}

TEST_CASE("engine names cannot be used for the fields of an instance") {
    Scene scene(Files{{"fields.lua", R"lua(
        local Fields = {}
        function Fields:OnCreate()
            self.speed = 4
            for _, name in ipairs({"gameObject", "transform", "subscribe", "OnUpdate", "properties", "start", "every"}) do
                print(pcall(function() self[name] = 1 end))
                print(pcall(rawset, self, name, 1))
            end
            print(self.speed, self.unknown)
        end
        return Fields)lua"}});
    scene.script(scene.object("A"), "res://fields.lua");
    scene.frame();
    const Lines lines = scene.printed();
    REQUIRE(lines.size() == 15);
    for (std::size_t i = 0; i < 14; ++i) {
        CHECK_THAT(lines[i], ContainsSubstring("false"));
    }
    CHECK(lines.back() == "4\tnil");
}

TEST_CASE("a script turns itself off, and can remove itself") {
    Scene scene(Files{{"once.lua", R"lua(
        local Once = {}
        function Once:OnUpdate()
            print("update", self.enabled)
            self.enabled = false
        end
        function Once:OnDisable() print("disabled", self.enabled) self:destroy() end
        function Once:OnDestroy() print("destroyed", self.gameObject.name) end
        return Once)lua"}});
    GameObject& object = scene.object("A");
    scene.script(object, "res://once.lua");
    scene.frame();
    scene.frame();
    scene.frame();
    CHECK(scene.printed() == Lines{"update\ttrue", "disabled\tfalse", "destroyed\tA"});
    CHECK_FALSE(object.hasComponent<Script>());
}

TEST_CASE("scripts do not run in a world that is only edited") {
    Scene scene(Files{{"recorder.lua", recorder}}, corgi::WorldMode::Edit);
    scene.script(scene.object("A"), "res://recorder.lua");
    scene.frame();
    scene.frame();
    CHECK(scene.printed().empty());
    CHECK(scene.log->errorCount() == 0);
}

TEST_CASE("each world has its own state") {
    Scene first(Files{{"shared.lua", "return {value = 1}"}});
    Scene second(Files{{"shared.lua", "return {value = 1}"}});
    first.run("require('shared').value = 2");
    second.run("print(require('shared').value)");
    CHECK(second.printed() == Lines{"1"});
}

TEST_CASE("finalizers cannot reach a world that has ended") {
    std::shared_ptr<beagle::MemorySink> log;
    {
        Scene scene;
        log = scene.log;
        beagle::logger().addSink(log);
        scene.run("local keep = setmetatable({}, {__gc = function() Scene.createObject('late') end})\n"
                  "World.defineEvent('E', {'keep'})");
    }
    beagle::logger().removeSink(log.get());
    CHECK(log->errorCount() == 0);
}

#if MUTT_DEV
TEST_CASE("entering Lua from another thread triggers the assertion") {
    Scene scene;
    basenji::setAssertHandler([](const basenji::AssertInfo& info) { throw std::logic_error(std::string(info.condition)); });
    bool refused = false;
    std::thread([&] {
        try {
            static_cast<void>(scene.world->service<ScriptService>()->run("return 1", "test"));
        } catch (const std::logic_error&) {
            refused = true;
        }
    }).join();
    basenji::setAssertHandler(nullptr);
    CHECK(refused);
}
#endif

TEST_CASE("a script brings the components that it requires") {
    Scene scene(Files{{"needy.lua", "return {requires = {\"Sample\"}}"}});
    SECTION("when it is added") {
        scene.object("A");
        scene.run("Scene.find('A'):addScript('res://needy.lua')");
    }
    SECTION("when a scene file does not have them") {
        REQUIRE(scene.world
                    ->loadSceneText(R"({"format": "mutt.scene", "version": 1, "objects": [
                        {"id": "0000000000000001", "name": "A", "components": [
                          {"id": "00000000000000a1", "type": "Script",
                           "properties": {"script": {"path": "res://needy.lua"}}}]}]})",
                                    "res://a.scene")
                    .ok());
        CHECK(scene.log->contains("needs a Sample"));
    }
    CHECK_THAT(scene.errorOf("Scene.find('A'):getComponent('Sample'):destroy()"),
               ContainsSubstring("the Sample of \"A\" cannot be removed, because its Script needs it"));
}

TEST_CASE("a mistake in the requirements of a script is an error") {
    Scene scene(Files{{"unknown.lua", "return {requires = {\"Nope\"}}"}, {"text.lua", "return {requires = \"Sample\"}"}});
    scene.object("A");
    CHECK_THAT(scene.errorOf("Scene.find('A'):addScript('res://unknown.lua')"), ContainsSubstring("did not load"));
    CHECK(scene.log->contains("there is no component called \"Nope\""));
    CHECK_THAT(scene.errorOf("Scene.find('A'):addScript('res://text.lua')"), ContainsSubstring("did not load"));
    CHECK(scene.log->contains("requires must be a list of component names"));
}

TEST_CASE("the syntax of a script is checked without running it") {
    CHECK(checkSyntax("error('this must not run')", "res://a.lua").ok());
    const auto broken = checkSyntax("local x = 1\nreturn {", "res://a.lua");
    REQUIRE_FALSE(broken.ok());
    CHECK(broken.error().text().find("res://a.lua:2") != std::string::npos);
}
