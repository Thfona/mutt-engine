#include <chrono>

#include "script_fixture.h"

using namespace mutt;
using namespace mutt::husky;
using namespace mutt::husky::test;

namespace {

struct Reloading : Scene {
    using Scene::Scene;

    // Writes a file and loads it again, as the editor does.
    bool change(const std::string& name, const std::string& text) {
        REQUIRE(files.writeAtomic((root / name).generic_string(), text).ok());
        const std::string path = "res://" + name;
        REQUIRE(assets->reload(path).ok());
        const std::vector<std::string> paths{path};
        return world->service<ScriptService>()->reload(paths);
    }
    collie::Var get(const Script& script, const std::string& name) {
        const collie::Property* property = script.ownProperties()->findProperty(name);
        REQUIRE(property);
        return property->get(collie::TypeInfo::pointer(script));
    }
};

// The version is printed by every callback.
std::string counter(const std::string& version, const std::string& properties = "{ 'speed', 6 }, { 'list', Property.array(0) }") {
    return "local C = { properties = { " + properties + " } }\n"
           "local version = '" + version + "'\n"
           "function C:OnCreate() self.count = 0 print(version, 'create', self.speed, #self.list)\n"
           "    self:subscribe('Bang', function(s) print(version, 'bang', s.count) end) end\n"
           "function C:OnStart() print(version, 'start') end\n"
           "function C:OnUpdate() self.count = self.count + 1 self.speed = self.speed + 1 self.list[1] = 7 end\n"
           "function C:OnDestroy() print(version, 'destroy', self.count) end\n"
           "return C";
}

}  // namespace

TEST_CASE("a changed script starts over and keeps the values of its properties") {
    Reloading scene(Files{{"c.lua", counter("old")}});
    GameObject& object = scene.object("A");
    Script& script = scene.script(object, "res://c.lua");
    scene.frame();
    scene.frame();
    CHECK(scene.printed() == Lines{"old\tcreate\t6.0\t0", "old\tstart"});

    CHECK(scene.change("c.lua", counter("new")));

    CHECK(scene.printed() == Lines{"old\tdestroy\t1", "new\tcreate\t7.0\t1"});
    scene.frame();
    CHECK(scene.printed() == Lines{"new\tstart"});
    CHECK(scene.get(script, "speed") == collie::Var(8.0));
    // Only the new subscription is left.
    REQUIRE(object.events().emit("Bang", {}).ok());
    CHECK(scene.printed() == Lines{"new\tbang\t1"});
    CHECK(scene.log->errorCount() == 0);
}

TEST_CASE("a value gives way if its property changes its type or limits") {
    Reloading scene(Files{{"c.lua", counter("old")}});
    Script& script = scene.script(scene.object("A"), "res://c.lua");
    scene.frame();
    scene.frame();

    CHECK(scene.change("c.lua", counter("new", "{ 'speed', 1, max = 2 }, { 'list', 'text' }")));

    CHECK(scene.get(script, "speed") == collie::Var(2.0));
    CHECK(scene.get(script, "list") == collie::Var(std::string("text")));
}

TEST_CASE("a mistake in a changed script leaves the old version running") {
    const std::string text = GENERATE("return +", "error('no')", "return 5", "return { properties = 5 }");
    Reloading scene(Files{{"c.lua", counter("old")}});
    Script& script = scene.script(scene.object("A"), "res://c.lua");
    scene.frame();
    scene.frame();
    scene.log->clear();

    CHECK_FALSE(scene.change("c.lua", text));

    CHECK(scene.log->errorCount() == 1);
    scene.log->clear();
    scene.frame();
    CHECK(scene.get(script, "speed") == collie::Var(8.0));
    CHECK(scene.printed().empty());
    CHECK(scene.change("c.lua", counter("fixed")));
    CHECK(scene.printed() == Lines{"old\tdestroy\t2", "fixed\tcreate\t8.0\t1"});
}

TEST_CASE("a script that did not load starts once it is corrected") {
    Reloading scene(Files{{"c.lua", "return +"}});
    scene.script(scene.object("A"), "res://c.lua");
    scene.frame();
    scene.log->clear();

    CHECK(scene.change("c.lua", counter("fixed")));

    CHECK(scene.printed() == Lines{"fixed\tcreate\t6.0\t0"});
}

TEST_CASE("changing a required file reloads the scripts that use it") {
    Reloading scene(Files{{"base.lua", "return { name = 'one' }"},
                          {"middle.lua", "return require('base')"},
                          {"user.lua", "local b = require('middle') return { OnCreate = function() print(b.name) end }"},
                          {"other.lua", "return { OnCreate = function() print('other') end }"}});
    scene.script(scene.object("A"), "res://user.lua");
    scene.script(scene.object("B"), "res://other.lua");
    scene.frame();
    scene.printed();

    CHECK(scene.change("base.lua", "return { name = 'two' }"));
    CHECK(scene.printed() == Lines{"two"});

    CHECK_FALSE(scene.change("base.lua", "return +"));
    scene.printed();
    scene.script(scene.object("C"), "res://user.lua");
    scene.frame();
    CHECK(scene.printed() == Lines{"two"});
}

TEST_CASE("an event gets its new fields only if its script loads") {
    const auto file = [](const std::string& fields, const std::string& rest) {
        return "World.defineEvent('Scored', { " + fields + " }) " + rest;
    };
    Reloading scene(Files{{"e.lua", file("'points'", "return {}")}});
    scene.script(scene.object("A"), "res://e.lua");
    scene.frame();

    CHECK_FALSE(scene.change("e.lua", file("'amount'", "error('no')")));
    scene.run("World.emit('Scored', { points = 1 })");

    CHECK(scene.change("e.lua", file("'amount'", "return {}")));
    scene.run("World.emit('Scored', { amount = 1 })");
}

TEST_CASE("the table of an old version can no longer be used") {
    Reloading scene(Files{{"s.lua", "return { properties = { { 'speed', 1 } } }"}, {"store.lua", "return {}"}});
    scene.script(scene.object("A"), "res://s.lua");
    scene.frame();
    scene.run("require('store').old = Scene.find('A'):getScript('res://s.lua')");

    CHECK(scene.change("s.lua", "return { properties = { { 'speed', 2 } } }"));

    CHECK_THAT(scene.errorOf("require('store').old.speed = 5"), ContainsSubstring("expected a script instance"));
}

TEST_CASE("in the editor, only the properties of a changed script change") {
    Reloading scene(Files{{"c.lua", counter("old")}}, corgi::WorldMode::Edit);
    Script& script = scene.script(scene.object("A"), "res://c.lua");
    const collie::Property* speed = script.ownProperties()->findProperty("speed");
    REQUIRE(speed->set(collie::TypeInfo::pointer(script), 8.0).ok());

    CHECK(scene.change("c.lua", counter("new", "{ 'lives', 3 }")));
    CHECK(script.ownProperties()->properties.size() == 1);
    CHECK(script.unusedProperties().contains("speed"));

    CHECK(scene.change("c.lua", counter("newer", "{ 'lives', 3 }, { 'speed', 6 }")));
    CHECK(scene.get(script, "speed") == collie::Var(8.0));
    CHECK(script.unusedProperties().empty());
    CHECK(scene.printed().empty());

    CHECK_FALSE(scene.change("c.lua", "return +"));
    CHECK(scene.get(script, "speed") == collie::Var(8.0));
}

TEST_CASE("only finished changes to files are found") {
    Reloading scene(Files{{"c.lua", counter("old")}});
    scene.script(scene.object("A"), "res://c.lua");
    CHECK(scene.assets->reloadChanged("Script").empty());
    REQUIRE(scene.files.writeAtomic((scene.root / "c.lua").generic_string(), counter("a longer version")).ok());

    CHECK(scene.assets->reloadChanged("Script").empty());
    CHECK(scene.assets->reloadChanged("Script") == Lines{"res://c.lua"});
    CHECK(scene.assets->reloadChanged("Script").empty());
}

#if MUTT_DEV
TEST_CASE("an endless loop is stopped, and other scripts continue") {
    const std::string loop = GENERATE("while true do end", "while true do pcall(function() while true do end end) end",
                                      "coroutine.wrap(function() while true do end end)()");
    // An error that repeats is only logged once, so each case needs its own file.
    static int number = 0;
    const std::string name = "loop" + std::to_string(++number) + ".lua";
    Scene scene(Files{{name, "return { OnStart = function() " + loop + " end }"},
                      {"other.lua", "return { OnStart = function() print('other') end, OnUpdate = function() "
                                    "for i = 1, 300000 do end print('update') end }"}});
    scene.world->service<ScriptService>()->setTimeLimit(std::chrono::milliseconds(50));
    scene.script(scene.object("A"), "res://" + name);
    scene.script(scene.object("B"), "res://other.lua");
    scene.frame();

    scene.frame();

    const Lines lines = scene.printed();
    REQUIRE(lines.size() == 3);
    CHECK_THAT(lines[0], ContainsSubstring(name + ":1: stopped, because it ran for longer than 0.05 seconds"));
    CHECK(lines[1] == "other");
    CHECK(lines[2] == "update");
}
#endif
