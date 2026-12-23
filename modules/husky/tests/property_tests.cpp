#include "mutt/corgi/scene_edit.h"
#include "script_fixture.h"

using namespace mutt;
using namespace mutt::husky;
using namespace mutt::husky::test;

namespace {

const char* const declaring = R"lua(
local Player = {}
Player.properties = {
    { "speed", 6, min = 0, max = 100, tooltip = "Units per second" },
    { "lives", 3, integer = true },
    { "title", "hero", label = "Shown name" },
    { "alive", true },
    { "offset", Vec2(1, 2), step = 0.5 },
    { "area", Rect(0, 0, 4, 2) },
    { "bodyColor", Color("#FF0000FF") },
    { "mode", "walk", choices = { "walk", "fly" } },
    { "target", Property.object() },
    { "partner", Property.component("Sample") },
    { "helper", Property.asset("Script") },
    { "waypoints", Property.array(Vec2.zero) },
}
return Player
)lua";

const collie::Property& property(const Script& script, const std::string& name) {
    const collie::Property* found = script.ownProperties()->findProperty(name);
    REQUIRE(found);
    return *found;
}
collie::Var get(const Script& script, const std::string& name) {
    return property(script, name).get(collie::TypeInfo::pointer(script));
}
Result<void> set(Script& script, const std::string& name, collie::Var value) {
    return property(script, name).set(collie::TypeInfo::pointer(script), std::move(value));
}
std::string text(const corgi::GameObject& object) {
    auto data = corgi::writeObject(object);
    REQUIRE(data.ok());
    return collie::write(collie::Value(std::move(data).value())).value();
}

}  // namespace

TEST_CASE("a script declares its properties in order, with the types of their defaults") {
    const auto mode = GENERATE(corgi::WorldMode::Play, corgi::WorldMode::Edit);
    Scene scene(Files{{"player.lua", declaring}}, mode);

    const Script& script = scene.script(scene.object("A"), "res://player.lua");

    Lines found;
    for (const collie::Property& item : script.ownProperties()->properties) {
        found.push_back(item.name + ": " + item.type.name());
    }
    CHECK(found.size() == 12);
    CHECK(found.front() == "speed: number");
    CHECK(property(script, "speed").min == 0.0);
    CHECK(property(script, "speed").tooltip == "Units per second");
    CHECK(property(script, "speed").label == "Speed");
    CHECK(property(script, "title").label == "Shown name");
    CHECK(property(script, "lives").type.kind == collie::Kind::Int64);
    CHECK(property(script, "mode").type.kind == collie::Kind::Enum);
    CHECK(get(script, "lives") == collie::Var(std::int64_t{3}));
    CHECK(get(script, "offset") == collie::Var(Vec2{1, 2}));
    CHECK(get(script, "target").isNull());
    CHECK(scene.log->errorCount() == 0);
}

TEST_CASE("properties are fields of the instance from OnCreate on") {
    Scene scene(Files{{"player.lua", R"lua(
local Player = { properties = { { "speed", 6 }, { "names", Property.array("") } } }
function Player:OnCreate()
    print(self.speed, #self.names)
    self.speed = self.speed + 1
    table.insert(self.names, "b")
end
return Player
)lua"}});
    Script& script = scene.script(scene.object("A"), "res://player.lua");
    REQUIRE(set(script, "speed", 8.0).ok());
    REQUIRE(set(script, "names", collie::VarList{std::string("a")}).ok());

    scene.frame();

    CHECK(scene.printed() == Lines{"8.0\t1"});
    CHECK(get(script, "speed") == collie::Var(9.0));
    CHECK(get(script, "names") == collie::Var(collie::VarList{std::string("a"), std::string("b")}));
}

TEST_CASE("two objects with the same script have their own values") {
    Scene scene(Files{{"p.lua", "return { properties = { { 'list', Property.array(0) }, { 'n', 1 } } }"}});
    scene.script(scene.object("A"), "res://p.lua");
    scene.script(scene.object("B"), "res://p.lua");
    scene.frame();
    scene.run(R"lua(
        local a = Scene.find("A"):getScript("res://p.lua")
        local b = Scene.find("B"):getScript("res://p.lua")
        a.list[1] = 5
        a.n = 2
        print(#a.list, #b.list, a.n, b.n)
    )lua");
    CHECK(scene.printed() == Lines{"1\t0\t2.0\t1.0"});
}

TEST_CASE("assigning a property checks the type and the range") {
    Scene scene(Files{{"player.lua", declaring}});
    scene.script(scene.object("A"), "res://player.lua");
    scene.frame();
    const std::string player = "local p = Scene.find('A'):getScript('res://player.lua') ";
    CHECK_THAT(scene.errorOf(player + "p.speed = 'fast'"), ContainsSubstring("speed: expected number, but got text"));
    CHECK_THAT(scene.errorOf(player + "p.lives = 1.5"), ContainsSubstring("lives: "));
    CHECK_THAT(scene.errorOf(player + "p.mode = 'swim'"), ContainsSubstring("\"swim\" is not one of \"walk\", \"fly\""));
    CHECK_THAT(scene.errorOf(player + "p.partner = Scene.find('A').transform"), ContainsSubstring("partner: "));
    CHECK_THAT(scene.errorOf(player + "rawset(p, 'speed', 1)"), ContainsSubstring("is a property"));
    scene.log->clear();
    scene.run(player + R"lua(
        p.speed = 1000
        p.lives = 4.0
        p.mode = "fly"
        p.target = Scene.find("A")
        p.helper = "res://player.lua"
        print(p.speed, p.lives, p.mode, p.target.name, p.helper)
        p.target = nil
        print(p.target)
    )lua");
    const Lines lines = scene.printed();
    CHECK(lines == Lines{"100.0\t4\tfly\tA\tres://player.lua", "nil"});
}

TEST_CASE("mistakes in the list of properties are explained") {
    const auto [list, message] = GENERATE(table<std::string, std::string>({
        {"5", "properties must be a list"},
        {"{ speed = 5 }", "properties must be a list"},
        {"{ 'speed' }", "property 1 must be a table"},
        {"{ { 5, 5 } }", "property 1 must start with a name"},
        {"{ { 'a b', 5 } }", "property 1 must start with a name"},
        {"{ { 'speed' } }", "property \"speed\" needs a default value"},
        {"{ { 'speed', {} } }", "property \"speed\" needs a default value"},
        {"{ { 'enabled', true } }", "this name is reserved"},
        {"{ { 'a', 1 }, { 'a', 2 } }", "property \"a\" is declared twice"},
        {"{ { 'other', 1 } }", "something else with this name"},
        {"{ { 'a', 1, maximum = 2 } }", "there is no option \"maximum\""},
        {"{ { 'a', 'x', min = 2 } }", "there is no option \"min\""},
        {"{ { 'a', 1, min = 'x' } }", "min must be a number"},
        {"{ { 'a', 1, min = 5, max = 2 } }", "min is larger than max"},
        {"{ { 'a', 1, min = 5 } }", "the default is not between min and max"},
        {"{ { 'a', 1.5, integer = true } }", "the default: "},
        {"{ { 'a', 'x', choices = { 'y' } } }", "\"x\" is not one of \"y\""},
        {"{ { 'a', Property.component('Nothing') } }", "there is no component called \"Nothing\""},
        {"{ { 'a', Property.asset('Nothing') } }", "there is no type of asset called \"Nothing\""},
        {"{ { 'a', Property.array({}) } }", "an example of an item"},
    }));
    // An error that repeats is only logged once, so each case needs its own file.
    static int number = 0;
    const std::string name = "p" + std::to_string(++number) + ".lua";
    Scene scene(Files{{name, "return { other = 1, properties = " + list + " }"}});

    const Script& script = scene.script(scene.object("A"), "res://" + name);
    scene.frame();

    CHECK(script.ownProperties()->properties.empty());
    std::string errors;
    for (const beagle::LogMessage& entry : scene.log->messages()) {
        errors += entry.text + "\n";
    }
    CHECK_THAT(errors, ContainsSubstring(message));
}

TEST_CASE("a scene file keeps the values that differ from their defaults") {
    Scene scene(Files{{"player.lua", declaring}}, corgi::WorldMode::Edit);
    GameObject& object = scene.object("A");
    Script& script = scene.script(object, "res://player.lua");
    CHECK_THAT(text(object), !ContainsSubstring("speed"));
    REQUIRE(set(script, "speed", 8.0).ok());
    REQUIRE(set(script, "target", collie::ObjectRef{object.handle().index, object.handle().generation}).ok());
    REQUIRE(set(script, "waypoints", collie::VarList{Vec2{3, 4}}).ok());

    const std::string file = corgi::writeScene(scene.world->scene()).value();
    REQUIRE(scene.world->loadSceneText(file, "res://again.scene").ok());

    CHECK(corgi::writeScene(scene.world->scene()).value() == file);
    const GameObject& loaded = *scene.world->scene().roots().front();
    const Script& again = *loaded.getComponent<Script>();
    CHECK(get(again, "speed") == collie::Var(8.0));
    CHECK(get(again, "waypoints") == collie::Var(collie::VarList{Vec2{3, 4}}));
    CHECK(get(again, "target") == collie::Var(collie::ObjectRef{loaded.handle().index, loaded.handle().generation}));
}

TEST_CASE("saved values that no longer fit are kept or replaced, never an error") {
    Scene scene(Files{{"p.lua", "return { properties = { { 'speed', 6 }, { 'lives', 3 } } }"}, {"bad.lua", "return +"}},
                corgi::WorldMode::Edit);
    const auto file = [](const std::string& script) {
        return R"({"format": "mutt.scene", "version": 1, "objects": [{"id": "0000000000000001", "name": "A", "components": [
            {"id": "0000000000000002", "type": "Script", "properties": {"script": {"path": "res://)" + script + R"("},
             "properties": {"speed": "fast", "lives": 5, "jumps": 2}}}]}]})";
    };

    const auto loaded = scene.world->loadSceneText(file("p.lua"), "res://a.scene");
    INFO((loaded ? "" : loaded.error().text()));
    REQUIRE(loaded.ok());
    const Script* script = scene.world->scene().roots().front()->getComponent<Script>();
    CHECK(get(*script, "speed") == collie::Var(6.0));
    CHECK(get(*script, "lives") == collie::Var(5.0));
    CHECK(script->unusedProperties().contains("jumps"));
    CHECK_THAT(text(script->gameObject()), ContainsSubstring("jumps") && !ContainsSubstring("fast"));

    // Nothing is lost while a script does not load.
    REQUIRE(scene.world->loadSceneText(file("bad.lua"), "res://a.scene").ok());
    CHECK_THAT(text(*scene.world->scene().roots().front()),
               ContainsSubstring("jumps") && ContainsSubstring("fast") && ContainsSubstring("lives"));
}

TEST_CASE("the editor only reads what a script declares") {
    Scene scene(Files{{"library.lua", "return { speed = 4 }"},
                      {"p.lua", R"lua(
local library = require("library")
World.defineEvent("Scored", { "points" })
local P = { requires = { "Sample" }, properties = { { "speed", library.speed } } }
function P:OnCreate() print("ran") end
return P
)lua"},
                      {"early.lua", "Meter.level = 1 return {}"},
                      {"call.lua", "Meter.names() return {}"},
                      {"emit.lua", "World.emit('Bang') return {}"}},
                corgi::WorldMode::Edit);

    const Script& script = scene.script(scene.object("A"), "res://p.lua");
    scene.frame();

    CHECK(get(script, "speed") == collie::Var(4.0));
    CHECK(script.requirements().size() == 1);
    CHECK(scene.world->eventDispatcher().find("Scored") == nullptr);
    CHECK(scene.printed().empty());
    for (const std::string name : {"early", "call", "emit"}) {
        CHECK(scene.script(scene.object(name), "res://" + name + ".lua").ownProperties()->properties.empty());
        CHECK_THAT(scene.printed().front(), ContainsSubstring("only to read its properties"));
    }
}

TEST_CASE("references to deleted objects are emptied in the properties of scripts") {
    Scene scene(Files{{"player.lua", declaring}}, corgi::WorldMode::Edit);
    GameObject& target = scene.object("Target");
    Script& script = scene.script(scene.object("A"), "res://player.lua");
    REQUIRE(set(script, "target", collie::ObjectRef{target.handle().index, target.handle().generation}).ok());

    target.destroy();
    scene.world->applyDestruction();
    corgi::clearDeadReferences(scene.world->scene());

    CHECK(get(script, "target").isNull());
}
