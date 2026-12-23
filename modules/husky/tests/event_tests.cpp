#include "script_fixture.h"

using namespace mutt;
using namespace mutt::husky;
using namespace mutt::husky::test;

namespace {

const char* const listener = R"lua(
local Listener = {}
function Listener:OnCreate()
    World.defineEvent("Pressed", {"by", "count", "data"})
    self.subscription = self:subscribe("Pressed", self.onPressed)
    World.subscribe(self, "Pressed", self.onWorld)
    self:subscribe("Bang", self.onBang)
end
function Listener:onPressed(event)
    print("own", event.by and event.by.name, event.count, event.data and event.data.value)
end
function Listener:onWorld(event) print("world", event.count) end
function Listener:onBang(event) print("bang", event.source.name, event.power) end
return Listener
)lua";

struct ListenerScene : Scene {
    ListenerScene() : Scene(Files{{"listener.lua", listener}}) {
        script(object("A"), "res://listener.lua");
        frame();
    }
};

}  // namespace

TEST_CASE("events reach the object or the world that they are sent to") {
    ListenerScene scene;
    scene.run(R"lua(
        local a = Scene.find("A")
        a:emit("Pressed", {by = a, count = 2, data = {value = 7}})
        World.emit("Pressed", {count = 3})
        a:emit("Pressed"))lua");
    CHECK(scene.printed() == Lines{"own\tA\t2\t7", "world\t3", "own\tnil\tnil\tnil"});
}

TEST_CASE("engine events and script events use the same functions") {
    ListenerScene scene;
    GameObject* object = scene.world->scene().find("A");
    object->events().emit(Bang{object->handle(), 2.5f});
    scene.run("local a = Scene.find('A')\na:emit('Bang', {source = a})");
    CHECK(scene.printed() == Lines{"bang\tA\t2.5", "bang\tA\t1.0"});
}

TEST_CASE("a script listens to another object, and stops when its subscription is cancelled") {
    Scene scene(Files{{"watcher.lua", R"lua(
        local Watcher = {}
        function Watcher:OnCreate()
            self.subscription = Scene.find("Target"):subscribe(self, "Bang", self.onBang)
        end
        function Watcher:onBang() print("bang") end
        return Watcher)lua"}});
    scene.object("Target");
    scene.script(scene.object("Watcher"), "res://watcher.lua");
    scene.frame();
    scene.run(R"lua(
        local target = Scene.find("Target")
        target:emit("Bang")
        Scene.find("Watcher"):getScript("res://watcher.lua").subscription:cancel()
        target:emit("Bang"))lua");
    CHECK(scene.printed() == Lines{"bang"});
}

TEST_CASE("a script that is gone receives nothing") {
    ListenerScene scene;
    scene.world->scene().find("A")->destroy();
    scene.frame();
    scene.run("World.emit('Pressed', {count = 1})");
    CHECK(scene.printed().empty());
}

TEST_CASE("an error in a handler does not stop the others") {
    Scene scene(Files{{"bad.lua", R"lua(
        local Bad = {}
        function Bad:OnCreate() World.subscribe(self, "Bang", self.onBang) end
        function Bad:onBang() error("handler failed") end
        return Bad)lua"},
                 {"good.lua", R"lua(
        local Good = {}
        function Good:OnCreate() World.subscribe(self, "Bang", self.onBang) end
        function Good:onBang() print("good") end
        return Good)lua"}});
    scene.script(scene.object("A"), "res://bad.lua");
    scene.script(scene.object("B"), "res://good.lua");
    scene.frame();
    scene.run("World.emit('Bang')\nprint('after')");
    const Lines lines = scene.printed();
    REQUIRE(lines.size() == 3);
    CHECK_THAT(lines[0], ContainsSubstring("res://bad.lua:4: handler failed"));
    CHECK(lines[1] == "good");
    CHECK(lines[2] == "after");
}

TEST_CASE("mistakes with events are errors") {
    ListenerScene scene;
    scene.run("World.defineEvent('Pressed', {'by', 'count', 'data'})");
    CHECK_THAT(scene.errorOf("World.defineEvent('Pressed', {'by'})"), ContainsSubstring("already defined"));
    CHECK_THAT(scene.errorOf("World.defineEvent('Bang', {})"), ContainsSubstring("by the engine"));
    CHECK_THAT(scene.errorOf("World.emit('Nope')"), ContainsSubstring("no event called \"Nope\""));
    CHECK_THAT(scene.errorOf("World.emit('Pressed', {typo = 1})"), ContainsSubstring("no field \"typo\""));
    CHECK_THAT(scene.errorOf("World.emit('Bang', {typo = 1})"), ContainsSubstring("no field \"typo\""));
    CHECK_THAT(scene.errorOf("World.emit('Bang', {power = 'x'})"), ContainsSubstring("power: expected number"));
    CHECK_THAT(scene.errorOf("World.emit('Bang', 5)"), ContainsSubstring("table with the fields"));
    const std::string self = "local self = Scene.find('A'):getScript('res://listener.lua')\n";
    CHECK_THAT(scene.errorOf(self + "self:subscribe('Nope', print)"), ContainsSubstring("no event called"));
    CHECK_THAT(scene.errorOf(self + "self:subscribe('Bang', self.nope)"), ContainsSubstring("expected a function"));
    CHECK_THAT(scene.errorOf("World.subscribe({}, 'Bang', print)"), ContainsSubstring("script instance"));
}
