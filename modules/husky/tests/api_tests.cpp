#include "script_fixture.h"

using namespace mutt;
using namespace mutt::husky;
using namespace mutt::husky::test;

TEST_CASE("Vec2 has its operators and methods") {
    Scene scene;
    scene.run(R"lua(
        local function near(a, b) return math.abs(a - b) < 1e-4 end
        local a, b = Vec2(3, 4), Vec2(1, 2)
        assert(a.x == 3 and a.y == 4 and Vec2.zero == Vec2(0, 0))
        assert(a + b == Vec2(4, 6) and a - b == Vec2(2, 2) and -a == Vec2(-3, -4))
        assert(a * 2 == Vec2(6, 8) and 2 * a == Vec2(6, 8) and a / 2 == Vec2(1.5, 2))
        assert(a ~= b and a:length() == 5 and a:dot(b) == 11 and a:distance(Vec2(3, 0)) == 4)
        assert(near(a:normalized():length(), 1) and Vec2.zero:normalized() == Vec2.zero)
        assert(near(Vec2(0, 2):angle(), 90))
        assert(Vec2(1, 0):rotated(90):distance(Vec2(0, 1)) < 1e-4)
        assert(tostring(a) == "Vec2(3, 4)"))lua");
}

TEST_CASE("Rect and Color are made from numbers or text") {
    Scene scene;
    scene.run(R"lua(
        local r = Rect(1, 2, 3, 4)
        assert(r.x == 1 and r.y == 2 and r.width == 3 and r.height == 4 and r == Rect(1, 2, 3, 4))
        assert(r:contains(Vec2(2, 3)) and not r:contains(Vec2(0, 3)))
        assert(tostring(r) == "Rect(1, 2, 3, 4)")
        local c = Color(1, 0.5, 0)
        assert(c.r == 1 and c.g == 0.5 and c.b == 0 and c.a == 1)
        assert(Color("#FF000080").r == 1 and Color("#FF0000") == Color(1, 0, 0))
        assert(tostring(c) == "Color(1, 0.5, 0, 1)"))lua");
    CHECK_THAT(scene.errorOf("Color('red')"), ContainsSubstring("\"red\" is not a colour"));
}

TEST_CASE("values cannot be changed in place") {
    Scene scene;
    CHECK_THAT(scene.errorOf("Vec2(1, 2).x = 5"), ContainsSubstring("self.transform.position = Vec2(5, y)"));
    CHECK_THAT(scene.errorOf("Rect(0, 0, 1, 1).width = 5"), ContainsSubstring("cannot be changed in place"));
    CHECK_THAT(scene.errorOf("Color(1, 1, 1).a = 5"), ContainsSubstring("cannot be changed in place"));
    CHECK_THAT(scene.errorOf("return Vec2(1, 2).z"), ContainsSubstring("Vec2 has no field or method \"z\""));
    CHECK_THAT(scene.errorOf("return Vec2(1)"), ContainsSubstring("expected a number, but got nothing"));
    CHECK_THAT(scene.errorOf("return Vec2(1, 2) + 1"), ContainsSubstring("expected a Vec2, but got a number"));
}

TEST_CASE("objects are found, created, and changed") {
    Scene scene;
    scene.object("Parent");
    scene.run(R"lua(
        local parent = Scene.find("Parent")
        assert(Scene.find("Nobody") == nil and parent.parent == nil)
        local child = Scene.createObject("Child", parent)
        local second = Scene.createObject("Child", child)
        assert(child.parent == parent and #parent:getChildren() == 1 and parent:getChildren()[1] == child)
        assert(#Scene.findAll("Child") == 2 and parent:findChild("Child") == child)
        child.name = "Renamed"
        assert(Scene.find("Renamed") == child and tostring(child) == 'GameObject "Renamed"')
        child.active = false
        assert(not second.activeInHierarchy and second.active)
        child.runWhilePaused = true
        assert(child.runWhilePaused and child:isValid())
        assert(Scene.path() == ""))lua");
    scene.frame();
    CHECK(scene.world->objectCount() == 3);
}

TEST_CASE("an object gets another parent") {
    Scene scene;
    scene.object("Parent").transform().setPosition({10, 0});
    scene.object("Other", scene.world->scene().find("Parent"));
    scene.object("A").transform().setPosition({1, 2});
    scene.run(R"lua(
        local a, parent = Scene.find("A"), Scene.find("Parent")
        a:setParent(parent)
        assert(a.parent == parent and a.transform.worldPosition == Vec2(1, 2))
        assert(parent:getChildren()[2] == a)
        a:setParent(parent, {index = 1})
        assert(parent:getChildren()[1] == a)
        a:setParent(nil, {keepLocal = true})
        assert(a.parent == nil and a.transform.worldPosition == Vec2(-9, 2)))lua");
    CHECK_THAT(scene.errorOf("local p = Scene.find('Parent') p:setParent(p:getChildren()[1])"),
               ContainsSubstring("cannot be placed inside itself"));
    CHECK_THAT(scene.errorOf("Scene.find('A'):setParent(nil, {index = 0})"), ContainsSubstring("the first position is 1"));
}

TEST_CASE("equal handles are the same value, so they work as table keys") {
    Scene scene;
    scene.object("A");
    scene.run(R"lua(
        local seen = {}
        seen[Scene.find("A")] = "yes"
        seen[Scene.find("A").transform] = "transform"
        assert(seen[Scene.find("A")] == "yes" and seen[Scene.find("A").transform] == "transform")
        assert(Scene.find("A") ~= Scene.find("A").transform))lua");
}

TEST_CASE("components are added, found, and removed") {
    Scene scene;
    scene.object("A");
    scene.run(R"lua(
        local a = Scene.find("A")
        assert(a:getComponent("Sample") == nil and not a:hasComponent("Sample"))
        local sample = a:addComponent("Sample", {speed = 3, text = "hi", vector = Vec2(1, 2)})
        assert(sample.speed == 3 and sample.text == "hi" and sample.vector == Vec2(1, 2))
        assert(a:getComponent("Sample") == sample and a:hasComponent("Sample"))
        assert(sample.gameObject == a and sample.enabled)
        a:addComponent("Sample")
        assert(#a:getComponents("Sample") == 2 and #a:getComponents("Special") == 0)
        assert(tostring(sample) == 'Sample of "A"')
        sample.enabled = false
        assert(not sample.enabled)
        sample:destroy()
        assert(#a:getComponents("Sample") == 1 and sample:isValid()))lua");
    scene.frame();
    scene.run("assert(#Scene.find('A'):getComponents('Sample') == 1)");
    CHECK_THAT(scene.errorOf("Scene.find('A'):addComponent('Nope')"), ContainsSubstring("no component called \"Nope\""));
    CHECK_THAT(scene.errorOf("Scene.find('A'):addComponent('Transform')"), ContainsSubstring("already has a Transform"));
    CHECK_THAT(scene.errorOf("Scene.find('A'):addComponent('Sample', {speed = 'x'})"),
               ContainsSubstring("Sample.speed: expected number, but got text"));
    CHECK_THAT(scene.errorOf("Scene.find('A'):addComponent('Sample', {nope = 1})"), ContainsSubstring("\"nope\""));
    scene.run("assert(#Scene.find('A'):getComponents('Sample') == 1)");
}

TEST_CASE("a Transform moves its object and cannot be removed") {
    Scene scene;
    scene.object("A");
    scene.run(R"lua(
        local t = Scene.find("A").transform
        t.position = Vec2(1, 2)
        t.rotation = 90
        t.scale = Vec2(2, 2)
        assert(t.position == Vec2(1, 2) and t.rotation == 90 and t.worldPosition == Vec2(1, 2))
        assert(t:toWorld(Vec2(1, 0)):distance(Vec2(1, 4)) < 1e-4)
        assert(t:toLocal(Vec2(1, 4)):distance(Vec2(1, 0)) < 1e-4)
        t:teleport(Vec2(5, 5))
        assert(t.worldPosition == Vec2(5, 5)))lua");
    CHECK_THAT(scene.errorOf("Scene.find('A').transform:destroy()"), ContainsSubstring("cannot be destroyed"));
    CHECK_THAT(scene.errorOf("Scene.find('A').transform.enabled = false"), ContainsSubstring("cannot be disabled"));
    CHECK_THAT(scene.errorOf("Scene.find('A').transform.worldPosition = Vec2(1, 1)"),
               ContainsSubstring("Transform.worldPosition is read-only"));
}

TEST_CASE("every kind of property converts in both directions") {
    Scene scene(Files{{"some.lua", "return {}"}});
    scene.object("A").addComponent<Sample>();
    scene.run(R"lua(
        local a = Scene.find("A")
        local s = a:getComponent("Sample")
        s.flag = true                assert(s.flag == true)
        s.count = 5                  assert(s.count == 5 and math.type(s.count) == "integer")
        s.count = 6.0                assert(s.count == 6)
        s.speed = 2                  assert(s.speed == 2)
        s.text = "über"              assert(s.text == "über")
        s.vector = Vec2(1, 2)        assert(s.vector == Vec2(1, 2))
        s.rect = Rect(1, 2, 3, 4)    assert(s.rect == Rect(1, 2, 3, 4))
        s.region = Rect(1, 2, 3, 4)  assert(s.region == Rect(1, 2, 3, 4))
        s.region = nil               assert(s.region == nil)
        s.color = Color(0, 1, 0)     assert(s.color == Color(0, 1, 0))
        s.mood = "angry"             assert(s.mood == "angry")
        s.points = {Vec2(1, 1), Vec2(2, 2)}
        assert(#s.points == 2 and s.points[2] == Vec2(2, 2))
        s.points[1] = Vec2(9, 9)     assert(s.points[1] == Vec2(1, 1))
        s.points = {}                assert(#s.points == 0)
        s.target = a                 assert(s.target == a)
        s.target = nil               assert(s.target == nil)
        s.partner = a.transform      assert(s.partner == a.transform)
        s.asset = "res://some.lua"   assert(s.asset == "res://some.lua")
        s.asset = nil                assert(s.asset == nil)
        assert(s.fixed == 7))lua");
    CHECK(scene.log->errorCount() == 0);
}

TEST_CASE("values of the wrong type are errors that name the property") {
    Scene scene(Files{{"some.lua", "return {}"}});
    scene.object("A").addComponent<Sample>();
    const auto [code, message] = GENERATE(table<std::string, std::string>({
        {"s.flag = 1", "Sample.flag: expected boolean, but got a number"},
        {"s.count = 1.5", "Sample.count: expected a whole number"},
        {"s.count = '5'", "Sample.count: expected integer, but got text"},
        {"s.speed = nil", "Sample.speed: expected number, but got nothing"},
        {"s.vector = {1, 2}", "Sample.vector: expected Vec2, but got a table"},
        {"s.mood = 'sad'", "\"calm\", \"angry\""},
        {"s.points = {a = 1}", "other keys than 1, 2, 3"},
        {"s.points = {Vec2(1, 1), 5}", "expected Vec2, but got a number"},
        {"s.target = s", "expected GameObject, but got a Sample"},
        {"s.partner = s.gameObject", "expected Component, but got a GameObject"},
        {"s.asset = 5", "expected the path of an asset of type Script"},
        {"s.fixed = 1", "Sample.fixed is read-only"},
        {"s.nope = 1", "Sample has no property or method \"nope\""},
        {"return s.nope", "Sample has no property or method \"nope\""},
        {"s.gameObject = nil", "gameObject is read-only"},
        {"Meter.nope()", "Meter has no property or method \"nope\""},
    }));
    CHECK_THAT(scene.errorOf("local s = Scene.find('A'):getComponent('Sample')\n" + code), ContainsSubstring(message));
}

TEST_CASE("a number outside its range is clamped with a warning") {
    Scene scene;
    scene.object("A").addComponent<Sample>();
    scene.run("local s = Scene.find('A'):getComponent('Sample')\ns.speed = 50\nassert(s.speed == 10)");
    CHECK(scene.log->warningCount() == 1);
}

TEST_CASE("methods take optional tables and can return several values") {
    Scene scene;
    scene.object("A").addComponent<Sample>();
    scene.run(R"lua(
        local a = Scene.find("A")
        local s = a:getComponent("Sample")
        local whole, tenth = s:split(3.5)
        assert(whole == 3 and tenth == 5)
        local report = s:report(2)
        assert(report.number == 2 and #report.options.tags == 0 and report.options.mood == "calm")
        report = s:report(2, {tags = {"x"}, target = a, mood = "angry"})
        assert(report.options.tags[1] == "x" and report.options.target == a and report.options.mood == "angry"))lua");
    const std::string s = "local s = Scene.find('A'):getComponent('Sample')\n";
    CHECK_THAT(scene.errorOf(s + "s:report(-1)"), ContainsSubstring("test:2: Sample:report: the number is negative"));
    CHECK_THAT(scene.errorOf(s + "s:report()"), ContainsSubstring("missing the argument \"number\""));
    CHECK_THAT(scene.errorOf(s + "s:report(1, {wrong = 1})"), ContainsSubstring("Options has no field \"wrong\""));
    CHECK_THAT(scene.errorOf(s + "s:report(1, {tags = 5})"), ContainsSubstring("options: tags: expected"));
    CHECK_THAT(scene.errorOf(s + "s:report(1, {}, 3)"), ContainsSubstring("at most 2"));
    CHECK_THAT(scene.errorOf(s + "s.report(1)"), ContainsSubstring("colon"));
    CHECK_THAT(scene.errorOf(s + "s.report(s.gameObject.transform, 1)"),
               ContainsSubstring("Sample:report cannot be used on a Transform"));
}

TEST_CASE("services have properties and functions") {
    Scene scene;
    scene.run(R"lua(
        assert(Meter.level == 0.5)
        Meter.level = 2
        assert(Meter.level == 2 and #Meter.names() == 2 and Meter.names()[2] == "b")
        assert(Meter.find("a") == Vec2(1, 2) and Meter.find("z") == nil))lua");
    CHECK_THAT(scene.errorOf("Meter.level = 'x'"), ContainsSubstring("Meter.level: expected number"));
}

TEST_CASE("using a destroyed object raises an error, and isValid does not") {
    Scene scene(Files{{"holder.lua", R"lua(
        local Holder = {}
        function Holder:OnCreate()
            self.other = Scene.find("Other")
            self.sample = self.other:getComponent("Sample")
            self.script = self.other:getScript("res://plain.lua")
        end
        function Holder:check()
            print(self.other:isValid(), self.sample:isValid(), tostring(self.other))
            print(select(2, pcall(function() return self.other.name end)))
            print(select(2, pcall(function() self.sample.speed = 1 end)))
            print(select(2, pcall(function() return self.script.gameObject end)))
            print(self.script.value)
        end
        return Holder)lua"},
                 {"plain.lua", "return {value = 5}"}});
    GameObject& other = scene.object("Other");
    other.addComponent<Sample>();
    scene.script(other, "res://plain.lua");
    scene.script(scene.object("Holder"), "res://holder.lua");
    scene.frame();
    other.destroy();
    scene.frame();
    scene.run("Scene.find('Holder'):getScript('res://holder.lua'):check()");
    const Lines lines = scene.printed();
    REQUIRE(lines.size() == 5);
    CHECK(lines[0] == "false\tfalse\tGameObject (destroyed)");
    CHECK_THAT(lines[1], ContainsSubstring("the GameObject no longer exists"));
    CHECK_THAT(lines[2], ContainsSubstring("the Sample no longer exists"));
    CHECK_THAT(lines[3], ContainsSubstring("the script no longer exists"));
    CHECK(lines[4] == "5");
}

TEST_CASE("addScript returns the new instance at once") {
    Scene scene(Files{{"named.lua", "local N = {}\nfunction N:OnCreate() print('created', self.label) end\nreturn N"},
                 {"bad.lua", "x x"}});
    scene.object("A");
    scene.run(R"lua(
        local a = Scene.find("A")
        local named = a:addScript("res://named.lua")
        named.label = "hello"
        assert(a:getScript("res://named.lua") == named))lua");
    scene.frame();
    CHECK(scene.printed() == Lines{"created\thello"});
    CHECK_THAT(scene.errorOf("Scene.find('A'):addScript('res://bad.lua')"), ContainsSubstring("did not load"));
    CHECK_THAT(scene.errorOf("Scene.find('A'):addScript('named')"), ContainsSubstring("not the path of a script"));
}

TEST_CASE("a script instance has the shortcuts of its object") {
    Scene scene(Files{{"short.lua", R"lua(
        local Short = {}
        function Short:OnCreate()
            assert(self.gameObject.name == "A" and self.transform == self.gameObject.transform)
            assert(self:getComponent("Sample") == self.gameObject:getComponent("Sample"))
            assert(#self:getComponents("Sample") == 1 and self:getScript("res://short.lua") == self)
            print("ok")
        end
        return Short)lua"}});
    GameObject& object = scene.object("A");
    object.addComponent<Sample>();
    scene.script(object, "res://short.lua");
    scene.frame();
    CHECK(scene.printed() == Lines{"ok"});
}

TEST_CASE("scenes are changed at the end of the frame") {
    const char* text = R"lua({"format": "mutt.scene", "version": 1, "objects": [{"id": "0000000000000001", "name": "Next"}]})lua";
    Scene scene(Files{{"next.scene", text}});
    scene.object("Old");
    scene.run("Scene.load('res://next.scene')\nassert(Scene.find('Old'))");
    scene.frame();
    scene.run("assert(Scene.find('Next') and not Scene.find('Old') and Scene.path() == 'res://next.scene')\n"
              "Scene.find('Next').name = 'Changed'\nScene.reload()");
    scene.frame();
    scene.run("assert(Scene.find('Next'))");
}

TEST_CASE("calls from a coroutine work like any other") {
    Scene scene;
    scene.object("A");
    scene.run(R"lua(
        local names = {}
        local routine = coroutine.wrap(function()
            for _ = 1, 3 do
                names[#names + 1] = Scene.find("A").name
                coroutine.yield()
            end
            return Scene.find("A").nope
        end)
        routine() routine() routine()
        assert(#names == 3)
        local ok, message = pcall(routine)
        assert(not ok and message:find("no property"), message))lua");
}

TEST_CASE("everything that is built in has a description") {
    for (const BuiltInMember& member : builtInMembers()) {
        INFO(member.owner << "." << member.name);
        CHECK(std::string(member.description).ends_with("."));
        CHECK(std::string(member.signature).find(member.name) != std::string::npos);
    }
}

TEST_CASE("a script cannot give the engine a number that is infinite or undefined") {
    Scene scene;
    GameObject& object = scene.object("A");
    object.transform().setPosition({1, 2});
    const auto errorOf = [&](const std::string& code) {
        return scene.errorOf("local object = Scene.find('A')\n" + code);
    };

    for (const char* value : {"Vec2(0, 0) / 0", "Vec2(1, 0) / 0", "Vec2(1e300, 0)"}) {
        CAPTURE(value);
        CHECK_THAT(errorOf(std::string("object.transform.position = ") + value),
                   ContainsSubstring("test:2: Transform.position: the number is infinite or undefined"));
        CHECK_THAT(errorOf(std::string("object.transform:teleport(") + value + ")"),
                   ContainsSubstring("infinite or undefined"));
    }
    CHECK_THAT(errorOf("object.transform.rotation = 0 / 0"), ContainsSubstring("rotation: "));
    CHECK_THAT(errorOf("object.transform.rotation = 1e300"), ContainsSubstring("rotation: "));
    CHECK_THAT(errorOf("object:addComponent('Sample').speed = 0 / 0"), ContainsSubstring("speed: "));

    CHECK(object.transform().position() == Vec2{1, 2});
}

TEST_CASE("a script may keep any number in its own properties") {
    Scene scene(Files{{"timer.lua", R"lua(
        local Timer = { properties = { { "left", 1 }, { "part", 0.5, min = 0, max = 1 } } }
        function Timer:OnCreate()
            self.left = math.huge
            assert(self.left == math.huge)
            self.part = math.huge
            assert(self.part == 1)
            assert(not pcall(function() self.part = 0 / 0 end))
            print("done")
        end
        return Timer)lua"}});
    scene.script(scene.object("A"), "res://timer.lua");

    scene.frame();

    const Lines lines = scene.printed();
    CHECK(std::ranges::find(lines, "done") != lines.end());
}

TEST_CASE("a table with too many levels is refused, and does not overflow the stack") {
    Scene scene;
    const std::string nested = "local list = {}\nfor _ = 1, 200000 do list = { before = list } end\n";
    CHECK_THAT(scene.errorOf(nested + "Meter.keep({ history = list })"),
               ContainsSubstring("\"history\" has more than 100 tables inside each other"));
    CHECK_THAT(scene.errorOf("local list = {}\nfor _ = 1, 200000 do list = { list } end\nMeter.keep(list)"),
               ContainsSubstring("the table has more than 100 tables inside each other"));
}
