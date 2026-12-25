#include "script_fixture.h"

using namespace mutt;
using namespace mutt::husky;
using namespace mutt::husky::test;

TEST_CASE("everything that reaches the operating system is missing") {
    Scene scene;
    scene.run(R"lua(
        for _, name in ipairs({"io", "package", "debug", "dofile", "loadfile", "collectgarbage", "warn"}) do
            assert(_G[name] == nil, name)
        end
        for _, name in ipairs({"execute", "exit", "getenv", "remove", "rename", "setlocale", "tmpname", "difftime"}) do
            assert(os[name] == nil, name)
        end
        assert(string.dump == nil and ("").dump == nil))lua");
}

TEST_CASE("the allowed libraries work") {
    Scene scene;
    scene.run(R"lua(
        assert(string.upper("a") == "A" and ("b"):rep(2) == "bb")
        local list = {3, 1, 2}
        table.sort(list)
        assert(table.concat(list) == "123" and select("#", table.unpack(list)) == 3)
        assert(math.floor(1.5) == 1 and utf8.len("é") == 1)
        assert(type(os.time()) == "number" and type(os.clock()) == "number" and type(os.date()) == "string")
        assert(coroutine.wrap(function() coroutine.yield(5) end)() == 5)
        local count = 0
        for name in pairs(math) do count = count + 1 end
        assert(count > 10)
        assert(rawset({}, "a", 1).a == 1))lua");
}

TEST_CASE("the running version of Lua is the documented one") {
    Scene scene;
    scene.run("assert(_VERSION == 'Lua 5.4')");
}

TEST_CASE("precompiled code is refused, and text is not") {
    Scene scene;
    scene.run(R"lua(
        assert(load("return 1 + 1")() == 2)
        assert(load(function() return nil end))
        local env = {}
        load("x = 5", "chunk", "bt", env)()
        assert(env.x == 5)
        local result, message = load("\27Lua")
        assert(result == nil and message:find("binary"), message)
        result, message = load("\27Lua", "chunk", "b")
        assert(result == nil and message:find("binary"), message))lua");
}

TEST_CASE("global variables cannot be created or changed") {
    Scene scene;
    CHECK_THAT(scene.errorOf("score = 1"), ContainsSubstring("test:1: cannot assign to the global variable \"score\""));
    CHECK_THAT(scene.errorOf("function helper() end"), ContainsSubstring("\"helper\""));
    CHECK_THAT(scene.errorOf("print = nil"), ContainsSubstring("\"print\""));
    CHECK_THAT(scene.errorOf("_G.score = 1"), ContainsSubstring("\"score\""));
    CHECK_THAT(scene.errorOf("rawset(_G, 'score', 1)"), ContainsSubstring("shared"));
    CHECK_THAT(scene.errorOf("load('score = 1')()"), ContainsSubstring("\"score\""));
    CHECK_THAT(scene.errorOf("setmetatable(_G, {})"), ContainsSubstring("protected"));
    scene.run("assert(score == nil and helper == nil)");
}

TEST_CASE("shared libraries and engine tables cannot be changed") {
    Scene scene;
    for (const char* name : {"string", "table", "math", "utf8", "coroutine", "os", "Vec2", "World", "Log"}) {
        CHECK_THAT(scene.errorOf(std::string(name) + ".extra = 1"), ContainsSubstring(name));
        CHECK_THAT(scene.errorOf("rawset(" + std::string(name) + ", 'extra', 1)"), ContainsSubstring("shared"));
        CHECK_THAT(scene.errorOf("table.insert(" + std::string(name) + ", 1)"), ContainsSubstring("cannot change"));
    }
    CHECK_THAT(scene.errorOf("getmetatable('').__index.upper = nil"), ContainsSubstring("index a boolean"));
    CHECK_THAT(scene.errorOf("Meter.names = nil"), ContainsSubstring("Meter"));
}

TEST_CASE("require runs a file once and returns its result") {
    Scene scene(Files{{"lib/tools.lua", "print('runs')\nreturn {value = 1}"}, {"nothing.lua", "local x = 1"}});
    scene.run(R"lua(
        local tools = require("lib.tools")
        tools.value = 2
        assert(require("lib.tools").value == 2)
        assert(require("nothing") == true))lua");
    CHECK(scene.printed() == Lines{"runs"});
}

TEST_CASE("require explains what went wrong") {
    Scene scene(Files{{"a.lua", "return require('b')"}, {"b.lua", "return require('a')"}, {"broken.lua", "x x"}});
    CHECK_THAT(scene.errorOf("require('missing')"), ContainsSubstring("res://missing.lua did not load"));
    CHECK_THAT(scene.errorOf("require('../secret')"), ContainsSubstring("not the name of a script"));
    CHECK_THAT(scene.errorOf("require('res://a.lua')"), ContainsSubstring("not the name of a script"));
    CHECK_THAT(scene.errorOf("require('a')"), ContainsSubstring("res://a.lua requires itself"));
    CHECK_THAT(scene.errorOf("require('broken')"), ContainsSubstring("res://broken.lua:1:"));
    CHECK_THAT(scene.errorOf("require('broken')"), ContainsSubstring("did not load"));
}

TEST_CASE("print and Log write to the log with the file and line") {
    Scene scene;
    scene.run("print('a', 1, nil, Vec2(1, 2.5))\nLog.info('info')\nLog.warn('warn')\nLog.error('error')\nLog.debug('debug')");
    const auto messages = scene.log->messages();
    REQUIRE(messages.size() >= 4);
    CHECK(messages[0].text == "test:1: a\t1\tnil\tVec2(1, 2.5)");
    CHECK(messages[0].severity == beagle::Severity::Info);
    CHECK(messages[1].text == "test:2: info");
    CHECK(messages[2].text == "test:3: warn");
    CHECK(messages[2].severity == beagle::Severity::Warning);
    CHECK(messages[3].text == "test:4: error");
    CHECK(messages[3].severity == beagle::Severity::Error);
    CHECK(messages[3].category == "script");
}

TEST_CASE("pairs shows what a shared library has, without a way to change it") {
    Scene scene;
    scene.run(R"lua(
        local names = {}
        local iterate, shared, first = pairs(math)
        for name, value in iterate, shared, first do
            names[name] = value
        end
        assert(names.floor == math.floor and names.pi == math.pi)
        for name in pairs(_G) do
            names[name] = true
        end
        assert(names.print and names.Vec2)
        assert(not pcall(function() shared.floor = nil end))
        assert(math.floor(1.5) == 1))lua");
}
