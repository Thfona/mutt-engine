#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cmath>

#include "mutt/basset/audio_service.h"
#include "mutt/boxer/rigidbody.h"
#include "mutt/corgi/game_object.h"
#include "mutt/dalmatian/image.h"
#include "mutt/dalmatian/text_renderer.h"
#include "mutt/terrier/headless_engine.h"

using namespace mutt;
using namespace mutt::terrier;

// Uses the functions of every module from Lua. The modules' own tests check in detail what they do.

namespace {

// A sound of the given length, in a WAV file with one channel of 8 bits.
std::string sound(double seconds) {
    const auto size = static_cast<std::uint32_t>(seconds * 8000.0);
    const auto number = [](std::uint32_t value, int bytes) {
        std::string text;
        for (int i = 0; i < bytes; ++i) {
            text += static_cast<char>((value >> (8 * i)) & 0xFF);
        }
        return text;
    };
    return "RIFF" + number(36 + size, 4) + "WAVEfmt " + number(16, 4) + number(1, 2) + number(1, 2) + number(8000, 4) +
           number(8000, 4) + number(1, 2) + number(8, 2) + "data" + number(size, 4) + std::string(size, '\xA0');
}

struct Game {
    HeadlessEngine engine;

    static HeadlessOptions options(const std::string& script) {
        dalmatian::Image image{{64, 32}, std::vector<std::byte>(std::size_t{64} * 32 * 4, std::byte{255})};
        const auto png = dalmatian::encodePng(image);
        REQUIRE(png.ok());
        HeadlessOptions options;
        options.files = {
            {"project.mutt", R"({"format": "mutt.project", "version": 1, "name": "Test", "saveVersion": 3, "sections": {
                "physics": {"gravity": [0, 0]},
                "input": {"actions": {
                  "fire": {"type": "button", "bindings": ["key:F", "mouse:Left", "pad:RightTrigger"]},
                  "move": {"type": "axis", "bindings": [{"negative": "key:A", "positive": "key:D"}]},
                  "aim": {"type": "vector", "bindings": ["pad:LeftStick"]},
                  "pause": {"type": "button", "bindings": ["key:Escape", "pad:Start"]}},
                  "contexts": {"vehicle": {"actions": {"honk": {"type": "button", "bindings": ["key:F"]}}}}}}})"},
            {"image.png", std::string(reinterpret_cast<const char*>(png->data()), png->size())},
            {"some.tileset", R"({"format": "mutt.tileset", "version": 1, "texture": {"path": "res://image.png"},
                "tileSize": [32, 32], "tiles": {"1": {"collision": "full", "properties": {"damage": 5, "surface": "lava"}}}})"},
            {"walk.anim", R"({"format": "mutt.anim", "version": 1, "texture": {"path": "res://image.png"},
                "loop": false, "frames": [{"region": [0, 0, 32, 32], "duration": 0.1, "event": "step"},
                                          {"region": [32, 0, 32, 32], "duration": 0.1}]})"},
            {"hero.states", R"({"format": "mutt.states", "version": 1, "start": "walk",
                "parameters": {"speed": 0, "grounded": true, "wave": "trigger"},
                "states": {"walk": {"clip": {"path": "res://walk.anim"}}, "jump": {"clip": {"path": "res://walk.anim"}}},
                "transitions": [{"from": "walk", "to": "jump", "when": [["grounded", "==", false], ["speed", ">", 1]]},
                                {"from": "jump", "to": "walk", "when": [["wave"]]}]})"},
            {"beep.wav", sound(0.1)},
            {"tune.wav", sound(1.0)},
            {"test.lua", script},
            {"empty.lua", "return {}"},
            {"asker.lua", R"(local Asker = {}
                function Asker:OnStart()
                    local grid = Scene.find("Test"):getComponent("NavGrid")
                    grid:findPath(Vec2(0, 0), Vec2(1, 1), function() error("too late") end)
                    self.gameObject:destroy()
                end
                return Asker)"},
            {"test.scene", R"({"format": "mutt.scene", "version": 1, "objects": [
              {"id": "0000000000000001", "name": "Camera", "components": [{"id": "00000000000000a1", "type": "Camera"}]},
              {"id": "0000000000000002", "name": "Test", "components": [
                {"id": "00000000000000a2", "type": "Script", "properties": {"script": {"path": "res://test.lua"}}}]}]})"}};
        return options;
    }
    explicit Game(const std::string& script) : engine(options(script)) { engine.loadScene("res://test.scene"); }
    void finish(int frames) {
        engine.run(frames);
        CHECK(engine.log().contains("done"));
        for (const auto& message : engine.log().messages()) {
            if (message.severity >= beagle::Severity::Warning) {
                FAIL_CHECK(message.text);
            }
        }
    }
};

}  // namespace

TEST_CASE("scripts use tilemaps") {
    Game game(R"lua(
        local Test = {}
        function Test:OnStart()
            local map = self.gameObject:addComponent("Tilemap", { tileset = "res://some.tileset" })
            map:setTile(2, -1, 1)
            assert(map:getTile(2, -1) == 1 and map:getTile(0, 0) == -1)
            map:setTile(7, 7, 1, { flipX = true, rotation = 90 })
            local placed = map:getTileOrientation(7, 7)
            assert(map:getTile(7, 7) == 1 and placed.flipX and placed.rotation == 90)
            assert(map:getTileOrientation(2, -1).rotation == 0 and map:getTileOrientation(0, 0) == nil)
            assert(not pcall(map.setTile, map, 7, 7, 1, { rotation = 45 }))
            map:setTile(7, 7, -1)
            local x, y = map:worldToCell(Vec2(2.5, -0.5))
            assert(x == 2 and y == -1 and math.type(x) == "integer")
            assert(not pcall(function() map:setTile(0, 0, 99) end))
            assert(map:getTileProperty(2, -1, "damage") == 5 and map:getTileProperty(2, -1, "surface") == "lava")
            assert(map:getTileProperty(2, -1, "other") == nil and map:getTileProperty(0, 0, "damage") == nil)
            for name, value in pairs({ damage = 5, surface = "lava" }) do
                local cells = map:findTiles(name, value)
                assert(#cells == 1 and cells[1].x == 2 and cells[1].y == -1)
            end
            assert(#map:findTiles("damage", 6) == 0)
            print("done")
        end
        return Test)lua");
    game.finish(3);
}

TEST_CASE("scripts search paths with a function and in a task") {
    Game game(R"lua(
        local Test = {}
        function Test:OnStart()
            local map = self.gameObject:addComponent("Tilemap", { tileset = "res://some.tileset", cellSize = Vec2(1, 1) })
            for x = 0, 6 do
                for y = 0, 2 do
                    map:setTile(x, y, x == 3 and y < 2 and 1 or 0)
                end
            end
            local grid = self.gameObject:addComponent("NavGrid", { diagonal = false })
            assert(grid:costAt(Vec2(0.5, 0.5)) == 1 and grid:costAt(Vec2(3.5, 0.5)) == nil)
            local from, to = Vec2(0.5, 0.5), Vec2(6.5, 0.5)

            local answers, inThisFrame = 0, true
            grid:findPath(from, to, function(path)
                answers = answers + 1
                self.path = path
                assert(not inThisFrame)
            end)
            grid:findPath(from, Vec2(50, 50), function(path) assert(path == nil) answers = answers + 1 end)
            grid:findPath(from, to, function() error("cancelled") end):cancel()
            assert(not pcall(function() grid:findPath(from, to) end))
            assert(not pcall(function() grid:findPath(from, to, print, { size = 0 }) end))
            local works, message = pcall(function() grid:waitForPath(from, to) end)
            assert(not works and message:find("NavGrid:waitForPath only works in a task", 1, true), message)

            -- The one that asked is destroyed before the answer.
            local other = Scene.createObject("Other")
            other:addComponent("Script", { script = "res://asker.lua" })

            inThisFrame = false
            self:subscribe("NavChanged", function(_, event) self.area = event.area end)
            self:start(function()
                local path = grid:waitForPath(from, to)
                assert(answers == 2 and path.complete and path.cost == 10)
                assert(path.points[1] == from and path.points[#path.points] == to and self.path.cost == 10)
                assert(grid:isPathClear(path) and not grid:isPathClear(path, { size = 2 }))
                local near = grid:waitForPath(from, Vec2(3.5, 0.5), { nearest = true })
                assert(not near.complete and near.points[2] == Vec2(2.5, 0.5))
                assert(grid:waitForPath(from, Vec2(3.5, 0.5)) == nil)
                map:setTile(3, 2, 1)
                assert(not grid:isPathClear(path))
                Wait.event(self.gameObject, "NavChanged")
                Wait.frame()
                assert(self.area == Rect(3, 2, 1, 1))
                print("done")
            end)
        end
        return Test)lua");
    game.finish(20);
}

TEST_CASE("scripts place sounds, which the camera hears") {
    Game game(R"lua(
        local Test = {}
        function Test:OnStart()
            Audio.playOnce("res://beep.wav", { position = Vec2(3, 0), maxDistance = 10, falloff = "smooth" })
            assert(not pcall(Audio.playOnce, "res://beep.wav", { position = Vec2(3, 0), panStrength = 2 }))
            local source = self.gameObject:addComponent("AudioSource", { clip = "res://tune.wav", positional = true })
            assert(source.minDistance == 2 and source.maxDistance == 20 and source.falloff == "linear")
            source.maxDistance = 8
            source:play()
            self.gameObject:addComponent("AudioListener")
            self:start(function()
                Wait.seconds(0.05)
                assert(source:isPlaying())
                print("done")
            end)
        end
        return Test)lua");
    game.finish(10);
}

TEST_CASE("the camera in use hears positional sounds, with its turn") {
    Game game(R"lua(
        local Test = {}
        function Test:OnStart()
            Audio.playOnce("res://tune.wav", { position = Vec2(5, 0) })
            print("done")
        end
        return Test)lua");
    const auto sides = [&] {
        const auto mixed = game.engine.world().service<basset::AudioService>()->mixed();
        std::array<float, 2> sums{};
        for (std::size_t i = 0; i < mixed.size(); ++i) {
            sums[i % 2] += std::abs(mixed[i]);
        }
        return sums;
    };
    game.finish(4);
    CHECK(sides()[1] > sides()[0] * 1.2f);
    game.engine.world().scene().find("Camera")->transform().setRotation(180.0f);
    game.engine.run(4);
    CHECK(sides()[0] > sides()[1] * 1.2f);
}

TEST_CASE("scripts read what a map says about an object") {
    Game game(R"lua(
        local Test = {}
        function Test:OnStart()
            local object = self.gameObject:addComponent("MapObject", { kind = "chest", size = Vec2(1, 2) })
            object.properties = { { name = "gold", number = 5 }, { name = "owner", object = self.gameObject },
                                  { name = "open", flag = true }, { name = "label", text = "old" } }
            assert(object.kind == "chest" and object.size == Vec2(1, 2) and not object.closed)
            assert(object:get("gold") == 5 and math.type(object:get("gold")) == "integer")
            assert(object:get("owner") == self.gameObject and object:get("open") and object:get("label") == "old")
            assert(object:get("other") == nil)
            print("done")
        end
        return Test)lua");
    game.finish(3);
}

TEST_CASE("scripts use animators") {
    Game game(R"lua(
        local Test = {}
        function Test:OnStart()
            self:getComponent("Script")
            self.sprite = self.gameObject:addComponent("SpriteRenderer")
            self.animator = self.gameObject:addComponent("Animator", { playOnStart = false, speed = 2 })
            self.animator:play("res://walk.anim")
            assert(self.animator:isPlaying() and self.animator.clip == "res://walk.anim")
            self.frames = 0
        end
        function Test:OnUpdate(dt)
            self.frames = self.frames + 1
            if self.frames == 20 then
                assert(not self.animator:isPlaying() and self.sprite.region == Rect(32, 0, 32, 32))
                self.animator.loop = true
                self.animator:restart()
                assert(self.animator:isPlaying())
                self.animator:stop()
                assert(not self.animator:isPlaying())
                print("done")
            end
        end
        return Test)lua");
    game.finish(25);
}

TEST_CASE("scripts push bodies") {
    Game game(R"lua(
        local Test = {}
        function Test:OnStart()
            self.gameObject:addComponent("BoxCollider")
            self.body = self.gameObject:addComponent("Rigidbody")
            self.steps = 0
        end
        function Test:OnFixedUpdate(dt)
            self.steps = self.steps + 1
            if self.steps == 2 then
                self.body:applyImpulse(Vec2(1, 0))
                self.body:applyAngularImpulse(0.1)
            elseif self.steps > 2 and self.steps < 10 then
                self.body:applyForce(Vec2(0, 5))
                self.body:applyForce(Vec2(0, 5), self.transform.worldPosition)
                self.body:applyTorque(0.5)
            elseif self.steps == 20 then
                assert(self.body.velocity.x > 0.9 and self.body.velocity.y > 0.5 and self.body.angularVelocity > 0)
                print("done")
            end
        end
        return Test)lua");
    game.finish(25);
}

TEST_CASE("scripts ask the physics what is where") {
    Game game(R"lua(
        local Test = {}
        function Test:OnStart()
            local box = Scene.createObject("Box")
            box:addComponent("BoxCollider")
            box.transform.position = Vec2(5, 0)
        end
        function Test:OnUpdate()
            if self.done then return end
            local from, to = Vec2(0, 0), Vec2(10, 0)
            local hit = Physics.raycast(from, to)
            if not hit then return end
            assert(hit.gameObject.name == "Box" and hit.point:distance(Vec2(4.5, 0)) < 0.01)
            assert(#Physics.raycastAll(from, to) == 1)
            assert(#Physics.overlapBox(Vec2(5, 0), Vec2(1, 1)) == 1)
            assert(#Physics.overlapCircle(Vec2(5, 1), 0.6) == 1)
            assert(#Physics.overlapPoint(Vec2(5, 0)) == 1)
            assert(Physics.castBox(from, to, Vec2(1, 1)).point.x > 4.4)
            assert(Physics.castCircle(from, to, 0.5).gameObject == hit.gameObject)
            assert(Physics.raycast(from, to, { layers = { "default" }, ignore = hit.gameObject }) == nil)
            Physics.gravity = Vec2(0, -5)
            assert(Physics.gravity == Vec2(0, -5))
            self.done = true
            print("done")
        end
        return Test)lua");
    game.finish(10);
}

TEST_CASE("scripts move characters") {
    Game game(R"lua(
        local Test = {}
        function Test:OnStart()
            self.body = self.gameObject:addComponent("CharacterController")
            self.steps = 0
        end
        function Test:OnFixedUpdate(dt)
            self.steps = self.steps + 1
            local result = self.body:move(Vec2(3, 0), dt)
            assert(result.groundVelocity == Vec2(0, 0))
            self.body:dropThrough()
            assert(result.velocity == Vec2(3, 0) and not result.grounded and not result.hitWall)
            if self.steps == 10 then
                assert(math.abs(self.transform.position.x - 0.5) < 0.01)
                print("done")
            end
        end
        return Test)lua");
    game.finish(20);
}

TEST_CASE("scripts read every kind of input") {
    Game game(R"lua(
        local Test = {}
        function Test:OnUpdate()
            if Input.wasPressed("fire") then
                assert(Input.isDown("fire") and not Input.wasReleased("fire"))
                assert(Input.axis("move") == 1 and Input.vector("aim").x > 0.9)
                assert(Input.mousePosition() == Vec2(30, 40) and Input.mouseDelta() == Vec2(3, 4))
                assert(Input.mouseWheel() == Vec2(0, 1) or Input.mouseWheel() == 1)
                self.pressed = true
            elseif self.pressed and Input.wasReleased("fire") then
                print("done")
            end
        end
        return Test)lua");
    game.engine.run(2);
    game.engine.press("mouse:Left");
    game.engine.press("key:D");
    game.engine.press("pad:LeftStickX");
    game.engine.platform().push(newfoundland::MouseMoveEvent{{30, 40}, {3, 4}});
    game.engine.platform().push(newfoundland::MouseWheelEvent{{0, 1}});
    game.engine.run(1);
    game.engine.release("mouse:Left");
    game.finish(1);
}

TEST_CASE("scripts control the screen, time, and the game") {
    Game game(R"lua(
        local Test = {}
        function Test:OnStart()
            assert(Screen.camera().gameObject.name == "Camera" and Screen.size() == Vec2(1280, 720))
            local point = Screen.fromWorld(Vec2(1, 1))
            assert(Screen.toWorld(point):distance(Vec2(1, 1)) < 0.001)
            local area = Screen.area()
            assert(area.x == 0 and area.y == 0 and area.width == 1280 and area.height == 720)
            local camera = Screen.camera()
            camera.zoom, camera.smoothTime, camera.bounds = 2, 0.5, Rect(-5, -5, 10, 10)
            camera:snap()
            assert(Time.delta > 0 and Time.fixedDelta > 0 and Time.elapsed >= 0 and not Time.paused)
            Time.timeScale = 0.5
            assert(Time.timeScale == 0.5)
            self.gameObject.runWhilePaused = true
            Time.setPaused(true)
        end
        function Test:OnUpdate()
            if Time.paused then
                assert(Time.delta == 0 and Time.unscaledDelta > 0)
                print("done")
                Game.quit()
            end
        end
        return Test)lua");
    game.finish(4);
    CHECK(game.engine.quitRequested());
}

TEST_CASE("scripts load assets in the background") {
    Game game(R"lua(
        local Test = {}
        function Test:OnStart()
            self.loading = Assets.loadAsync({ "res://some.tileset", "res://walk.anim" })
            assert(not self.loading.ready and self.loading.progress == 0)
            assert(self.loading == self.loading and tostring(self.loading) == "AssetLoad")
            assert(not pcall(function() self.loading.progress = 1 end))
            assert(not pcall(function() self.loading.other = 1 end))
            assert(not pcall(function() return self.loading.cancel(self.gameObject) end))
            assert(not pcall(function() return self.gameObject.destroy(self.loading) end))
            local other = Assets.loadAsync({})
            other:cancel()
        end
        function Test:OnUpdate()
            if self.loading and self.loading.ready then
                assert(self.loading.progress == 1 and #self.loading.errors == 0)
                self.loading = nil
                print("done")
            end
        end
        return Test)lua");
    game.finish(10);
    CHECK(game.engine.engine().assets().loadedCount() >= 3);
}

TEST_CASE("scripts create prefab instances, keep objects, and change scene in the background") {
    HeadlessOptions options = Game::options(R"lua(
        local Test = {}
        function Test:OnStart()
            self.frames = (self.frames or 0) + 1
            local coin = Scene.instantiate("res://coin.prefab", { position = Vec2(3, 4), rotation = 90, name = "Mine" })
            assert(coin.name == "Mine" and coin.transform.position == Vec2(3, 4) and coin.transform.rotation == 90)
            assert(coin:findChild("Shine"))
            local other = Scene.instantiate("res://coin.prefab", { parent = coin })
            assert(other.name == "Coin" and other.parent == coin)
            assert(Scene.instantiate("res://coin.prefab").parent == nil)
            assert(not pcall(Scene.instantiate, "res://missing.prefab"))

            assert(not coin.persistent and not self.gameObject.persistent)
            self.gameObject.persistent = true
            assert(not pcall(function() other.persistent = true end))

            local failed = Scene.loadAsync("res://none.scene")
            self.loading = Scene.loadAsync("res://next.scene", { activate = false })
            assert(failed.error and not self.loading.error and not self.loading.ready and self.loading.progress == 0)
        end
        function Test:OnUpdate()
            if self.loading.ready and not self.changed then
                self.changed = true
                assert(self.loading.progress == 1 and Scene.path() == "res://test.scene")
                self.loading:activate()
            elseif Scene.find("Next") then
                assert(not Scene.find("Mine") and Scene.find("Test") == self.gameObject and self.frames == 1)
                print("done")
                Game.quit()
            end
        end
        return Test)lua");
    options.files["coin.prefab"] = R"({"format": "mutt.prefab", "version": 1, "objects": [
        {"id": "0000000000000001", "name": "Coin"},
        {"id": "0000000000000002", "name": "Shine", "parent": "0000000000000001"}]})";
    options.files["next.scene"] = R"({"format": "mutt.scene", "version": 1, "objects": [
        {"id": "0000000000000001", "name": "Next", "components": [{"id": "00000000000000a1", "type": "Camera"}]}]})";
    HeadlessEngine engine(std::move(options));
    engine.loadScene("res://test.scene");

    engine.run(20);

    CHECK(engine.log().contains("done"));
    // Both come from what the script tried on purpose.
    for (const auto& message : engine.log().messages()) {
        if (message.severity >= beagle::Severity::Warning) {
            CHECK((message.text.find("missing.prefab") != std::string::npos ||
                   message.text.find("none.scene") != std::string::npos));
        }
    }
}

TEST_CASE("scripts add scenes, move objects between them, and unload them") {
    HeadlessOptions options = Game::options(R"lua(
        local Test = {}
        function Test:OnStart()
            self.frames = 0
            self.main = self.gameObject.scene
            assert(self.main.path == "res://test.scene" and self.main:isLoaded() and #Scene.loaded() == 1)
            assert(not pcall(self.main.unload, self.main))
            self.house = Scene.load("res://house.scene", { add = true })
            assert(self.house.path == "res://house.scene" and not self.house:isLoaded() and not self.house.error)
            assert(not pcall(Scene.createObject, "Early", nil, self.house))
            self.loading = Scene.loadAsync("res://house.scene", { add = true, activate = false })
            assert(self.loading.scene and not self.loading.scene:isLoaded())
            self.missing = Scene.load("res://missing.scene", { add = true })
        end
        function Test:OnUpdate()
            self.frames = self.frames + 1
            if self.frames == 2 then
                assert(self.house:isLoaded() and self.missing.error and not self.missing:isLoaded())
                assert(#self.house:roots() == 1 and self.house:roots()[1] == Scene.find("Lamp"))
                assert(Scene.find("Lamp").scene.path == self.house.path and Scene.path() == "res://test.scene")
                local coin = Scene.instantiate("res://coin.prefab", { scene = self.house })
                assert(coin.scene == self.house and #self.house:roots() == 2)
                assert(Scene.createObject("Rug", nil, self.house).scene == self.house)
                coin:moveToScene(self.main)
                assert(coin.scene == self.main and coin.scene ~= self.house)
                local child = Scene.createObject("Child", coin)
                assert(not pcall(child.moveToScene, child, self.house))
                coin.persistent = true
                assert(coin.scene == nil and child.scene == nil)
                self.house:unload()
            elseif self.frames == 3 then
                assert(not self.house:isLoaded() and #self.house:roots() == 0)
                assert(not Scene.find("Rug") and Scene.find("Coin"))
            elseif self.frames > 3 and self.loading.ready then
                if not self.active then
                    self.active = true
                    self.loading:activate()
                else
                    assert(self.loading.scene:isLoaded() and #Scene.loaded() == 2)
                    print("done")
                    Game.quit()
                end
            end
        end
        return Test)lua");
    options.files["coin.prefab"] = R"({"format": "mutt.prefab", "version": 1, "objects": [
        {"id": "0000000000000001", "name": "Coin"}]})";
    options.files["house.scene"] = R"({"format": "mutt.scene", "version": 1, "objects": [
        {"id": "0000000000000001", "name": "Lamp"}]})";
    HeadlessEngine engine(std::move(options));
    engine.loadScene("res://test.scene");

    engine.run(30);

    CHECK(engine.log().contains("done"));
    for (const auto& message : engine.log().messages()) {
        INFO(message.text);
        CHECK((message.severity < beagle::Severity::Warning ||
               message.text.find("missing.scene") != std::string::npos));
    }
}

TEST_CASE("the body of a persistent object keeps moving through a scene change") {
    HeadlessOptions options = Game::options("return {}");
    options.files["test.scene"] = R"({"format": "mutt.scene", "version": 1, "objects": [
        {"id": "0000000000000002", "name": "Ball", "persistent": true, "components": [
          {"id": "00000000000000a1", "type": "Rigidbody"}, {"id": "00000000000000a2", "type": "CircleCollider"},
          {"id": "00000000000000a3", "type": "Camera"}]}]})";
    options.files["next.scene"] = R"({"format": "mutt.scene", "version": 1, "objects": []})";
    HeadlessEngine engine(std::move(options));
    corgi::World& world = engine.loadScene("res://test.scene");
    engine.run(2);
    world.scene().find("Ball")->getComponent<boxer::Rigidbody>()->setVelocity({6, 0});
    engine.run(10);
    const float before = world.scene().find("Ball")->transform().position().x;
    CHECK(before > 0.5f);

    world.requestScene("res://next.scene");
    engine.run(10);

    REQUIRE(world.scene().path() == "res://next.scene");
    CHECK(world.scene().find("Ball")->transform().position().x > before + 0.5f);
}

TEST_CASE("scripts change the text that is drawn") {
    HeadlessOptions options = Game::options(R"(
        local Score = {}
        function Score:OnStart()
            local text = self:getComponent("TextRenderer")
            assert(text.text == "0" and text.align == "center")
            text.text = "Punkte: 12 \u{72AC}"
            text.align = "right"
            text.size = 0.5
            text.wrapWidth = 4
            text.color = Color("#FF0000FF")
            Log.info("changed " .. text.text)
        end
        return Score
    )");
    options.files["test.scene"] = R"({"format": "mutt.scene", "version": 1, "objects": [
        {"id": "0000000000000001", "name": "Camera", "components": [{"id": "00000000000000a1", "type": "Camera"}]},
        {"id": "0000000000000002", "name": "Score", "components": [
          {"id": "00000000000000a2", "type": "TextRenderer", "properties": {"text": "0"}},
          {"id": "00000000000000a3", "type": "Script", "properties": {"script": {"path": "res://test.lua"}}}]}]})";
    HeadlessEngine engine(std::move(options));
    corgi::World& world = engine.loadScene("res://test.scene");

    engine.run(3);

    CHECK(engine.log().contains("changed Punkte: 12 \u72AC"));
    CHECK(engine.log().errorCount() == 0);
    const auto* text = world.scene().find("Score")->getComponent<dalmatian::TextRenderer>();
    CHECK(text->size() == 0.5f);
    CHECK(text->align() == dalmatian::TextAlign::Right);
}

TEST_CASE("scripts give each player a device, and a menu to one of them") {
    Game game(R"lua(
        local Test = {}
        function Test:OnCreate()
            self.players = 0
            World.subscribe(self, "GamepadDisconnected", function(_, e)
                assert(e.player == 2 and e.device == "gamepad1" and #Input.devicesOf(2) == 0)
                print("player 2 left")
            end)
        end
        function Test:OnUpdate()
            for _, device in ipairs(Input.pressedBy("fire")) do
                if not Input.playerOf(device) then
                    self.players = self.players + 1
                    Input.assignDevice(device, self.players)
                    print(device .. " is player " .. Input.playerOf(device))
                    UI.setPlayer(self.players)
                end
            end
            for player = 1, 2 do
                if Input.wasPressed("fire", player) then
                    print(player .. " fires with " .. Input.lastDevice(player))
                end
            end
            assert(not pcall(Input.isDown, "fire", 9) and not pcall(UI.setPlayer, 0))
        end
        return Test)lua");
    auto& platform = game.engine.platform();
    const auto pad = [&](bool down) {
        platform.push(newfoundland::GamepadAxisEvent{5, newfoundland::GamepadAxis::RightTrigger, down ? 1.0f : 0.0f});
        game.engine.run(1);
    };
    game.engine.run(1);
    game.engine.press("key:F");
    game.engine.run(1);
    game.engine.release("key:F");
    game.engine.run(1);
    platform.push(newfoundland::GamepadConnectedEvent{5, "Pad"});
    pad(true);
    pad(false);
    pad(true);
    platform.push(newfoundland::GamepadDisconnectedEvent{5});
    game.engine.run(2);
    CHECK(game.engine.log().contains("keyboard is player 1"));
    CHECK(game.engine.log().contains("gamepad1 is player 2"));
    CHECK_FALSE(game.engine.log().contains("1 fires"));
    CHECK(game.engine.log().contains("2 fires with gamepad"));
    CHECK(game.engine.log().contains("player 2 left"));
    CHECK(game.engine.log().errorCount() == 0);
}

TEST_CASE("scripts change what the player presses") {
    Game game(R"lua(
        local Test = {}
        function Test:OnCreate()
            self.frames = 0
            self.heard = {}
            self.gamepads = {}
            World.subscribe(self, "GamepadConnected", function(_, e) table.insert(self.gamepads, "+" .. e.name) end)
            World.subscribe(self, "GamepadDisconnected", function(_, e) table.insert(self.gamepads, "-" .. e.name) end)
            World.subscribe(self, "FocusChanged", function(_, e) self.focusedWindow = e.focused end)
        end
        function Test:onInput(binding)
            table.insert(self.heard, binding or "none")
        end
        function Test:OnUpdate()
            self.frames = self.frames + 1
            if self.frames == 1 then
                local bindings = Input.bindings("move")
                assert(#bindings == 1 and bindings[1].negative == "key:A" and bindings[1].positive == "key:D")
                assert(Input.bindings("fire")[2].binding == "mouse:Left")
                assert(Input.conflicts("fire", "key:A")[1] == "move" and #Input.conflicts("fire", "key:Q") == 0)
                assert(Input.displayName("key:Space") == "Space")
                Input.listen(self, { type = "button", device = "keyboard", cancel = "key:Escape" }, self.onInput)
            elseif self.frames == 2 then
                assert(self.heard[1] == "key:Q" and Input.lastDevice() == "keyboard")
                Input.rebind("fire", 1, self.heard[1])
                Input.rebind("move", 1, "key:J", "negative")
                assert(Input.bindings("fire")[1].binding == "key:Q" and Input.bindings("move")[1].negative == "key:J")
                Input.resetBindings("move")
                assert(Input.bindings("move")[1].negative == "key:A" and Input.bindings("fire")[1].binding == "key:Q")
                Input.resetBindings()
                assert(Input.bindings("fire")[1].binding == "key:F")
                assert(not pcall(Input.rebind, "fire", 9, "key:Q"))
                Input.pushContext(self, "vehicle")
            elseif self.frames == 3 then
                -- F was pressed in this frame.
                assert(Input.isDown("honk") and Input.wasPressed("vehicle/honk") and not Input.isDown("fire"))
                Input.popContext(self, "vehicle")
            elseif self.frames == 5 then
                assert(self.gamepads[1] == "+Pad" and self.gamepads[2] == "-Pad")
                assert(self.focusedWindow == false)
                print("done")
            end
        end
        return Test)lua");
    game.engine.run(1);
    game.engine.press("key:Q");
    game.engine.run(1);
    game.engine.release("key:Q");
    game.engine.press("key:F");
    game.engine.run(1);
    game.engine.release("key:F");
    game.engine.platform().push(newfoundland::GamepadConnectedEvent{1, "Pad"});
    game.engine.run(1);
    game.engine.platform().push(newfoundland::GamepadDisconnectedEvent{1});
    game.engine.platform().push(newfoundland::WindowFocusEvent{.focused = false});
    game.finish(1);
}

TEST_CASE("a pause menu made in Lua works with a mouse, a keyboard, and a gamepad") {
    // The game is paused with Escape or Start. The menu has two buttons in a stack.
    Game game(R"lua(
        local Test = {}
        local function label(parent, text)
            local object = Scene.createObject("Label", parent)
            object:addComponent("UIRect", { horizontal = "stretch", vertical = "stretch", margins = { 8, 4, 8, 4 } })
            object:addComponent("UIText", { text = text, overflow = "shrink" })
        end
        function Test:button(parent, name, handler)
            local object = Scene.createObject(name, parent)
            object:addComponent("UIRect", { size = Vec2(240, 60) })
            object:addComponent("UIImage", { tint = Color(0.2, 0.3, 0.5, 1) })
            object:addComponent("UIButton")
            label(object, name)
            object:subscribe(self, "Clicked", handler)
            object:subscribe(self, "Focused", function(_, e)
                assert(e.button.gameObject == object)
                self.sounds = self.sounds + 1
            end)
            object:subscribe(self, "Hovered", function(_, e) print("hovered " .. e.button.gameObject.name) end)
            return object
        end
        function Test:OnCreate()
            self.sounds = 0
            self.menu = Scene.createObject("Menu")
            self.menu.runWhilePaused = true
            local panel = Scene.createObject("Panel", self.menu)
            panel:addComponent("UIStack", { spacing = 20, fit = true, padding = { 30, 30, 30, 30 } })
            panel:addComponent("UIImage", { tint = Color(0, 0, 0, 0.5) })
            self.resume = self:button(panel, "Resume", self.onResume)
            self.quit = self:button(panel, "Quit", self.onQuit)
            self.menu:addComponent("Canvas", { modal = true, firstFocus = self.resume })
            self.menu:subscribe(self, "Cancelled", self.onResume)
            self.menu.active = false
        end
        function Test:onResume()
            print("resumed")
            Time.setPaused(false)
            self.menu.active = false
        end
        function Test:onQuit()
            assert(UI.focused() == self.quit)
            UI.clearFocus()
            assert(UI.focused() == nil)
            UI.focus(self.resume)
            assert(not pcall(UI.focus, self.menu))
            print("quit after " .. self.sounds .. " sounds")
        end
        function Test:OnUpdate()
            if Input.wasPressed("pause") then
                Time.setPaused(true)
                self.menu.active = true
            end
        end
        return Test)lua");
    HeadlessEngine& engine = game.engine;
    const auto count = [&](std::string_view text) {
        return std::ranges::count_if(engine.log().messages(), [&](const auto& m) { return m.text.find(text) != std::string::npos; });
    };
    const auto tap = [&](const char* input) {
        engine.press(input);
        engine.run(2);
        engine.release(input);
        engine.run(2);
    };
    engine.run(2);

    // The key that opens the menu does not close it.
    tap("key:Escape");
    CHECK(engine.find("Menu")->active());
    CHECK(count("resumed") == 0);
    tap("key:Escape");
    CHECK_FALSE(engine.find("Menu")->active());
    CHECK(count("resumed") == 1);

    // With a gamepad, down to the second button and up again.
    tap("pad:Start");
    REQUIRE(engine.find("Menu")->active());
    tap("pad:DPadDown");
    tap("pad:South");
    CHECK(count("quit after") == 1);
    tap("pad:South");  // the handler has put the first one in focus
    CHECK(count("resumed") == 2);

    // With the mouse. The buttons are 80 units apart.
    tap("pad:Start");
    engine.platform().push(newfoundland::MouseMoveEvent{.position = {640, 400}});
    tap("mouse:Left");
    CHECK(count("hovered Quit") == 1);
    CHECK(count("quit after") == 2);
    engine.platform().push(newfoundland::MouseMoveEvent{.position = {640, 320}});
    tap("mouse:Left");
    CHECK(count("resumed") == 3);
    CHECK_FALSE(engine.find("Menu")->active());
    CHECK(engine.log().errorCount() == 0);
    CHECK(engine.log().warningCount() == 0);
}

TEST_CASE("scripts play sounds and music") {
    Game game(R"lua(
        local Test = {}
        function Test:OnCreate()
            self.source = self.gameObject:addComponent("AudioSource", { clip = "res://beep.wav", volume = 0.5 })
            self:subscribe("SoundFinished", self.onFinished)
        end
        function Test:OnStart()
            local source = self.source
            assert(source.group == "effects" and source.volume == 0.5 and source.pitch == 1 and not source.loop)
            source:play({ fade = 0.02 })
            assert(source:isPlaying() and source.time == 0)
            source:pause()
            assert(not source:isPlaying())
            source:resume()
            source.time = 0.05
            assert(source:isPlaying() and math.abs(source.time - 0.05) < 0.001)
            source:fadeTo(0.25, 0.01)

            Audio.playMusic("res://tune.wav")
            Audio.playMusic("res://tune.wav", { fade = 0.5, loop = false })
            Audio.playOnce("res://beep.wav")
            Audio.playOnce("res://beep.wav", { volume = 0.5, pitch = 1.2, group = "ui", priority = 3 })
            assert(math.abs(Audio.volume("music") - 0.8) < 0.001 and Audio.volume("master") == 1)
            Audio.setVolume("music", 0.25)
            assert(Audio.volume("music") == 0.25)
            assert(not pcall(Audio.setVolume, "nothing", 1))
            assert(not pcall(Audio.playOnce, "res://beep.wav", { group = "nothing" }))
        end
        function Test:onFinished(event)
            assert(event.source == self.source and not event.source:isPlaying())
            assert(event.source.volume == 0.25)
            event.source:play()
            event.source:stop()
            event.source:play()
            event.source:stop({ fade = 0.01 })
            Audio.stopMusic()
            Audio.stopMusic({ fade = 0 })
            print("done")
        end
        return Test)lua");
    game.finish(20);
}

TEST_CASE("scripts wait for time, frames, events, and conditions") {
    Game game(R"lua(
        local Test = {}
        World.defineEvent("Opened", { "by" })
        function Test:OnCreate()
            self.ticks = 0
            self:every(0.1, function(me) me.ticks = me.ticks + 1 end)
            self.late = self:after(60, function() error("too late") end)
        end
        function Test:OnStart()
            self:start(function(me)
                assert(me == self)
                local before = Time.elapsed
                Wait.seconds(0.5)
                assert(math.abs(Time.elapsed - before - 0.5) < 0.03)
                Wait.unscaledSeconds(0.1)
                local now = Time.elapsed
                Wait.frame()
                assert(math.abs(Time.elapsed - now - Time.delta) < 0.0001)
                Wait.fixedStep()
                self:after(0.1, function() World.emit("Opened", { by = "a timer" }) end)
                assert(Wait.event(World, "Opened").by == "a timer")
                Wait.condition(function() return self.ticks >= 10 end)
                assert(self.late:isRunning())
                self.late:cancel()
                assert(not self.late:isRunning())
                print("done")
            end)
        end
        return Test)lua");
    game.finish(90);
}

TEST_CASE("scripts change animation states and hear animation events") {
    Game game(R"lua(
        local Test = {}
        function Test:OnStart()
            local animator = self.gameObject:addComponent("Animator", { states = "res://hero.states" })
            self:start(function()
                assert(Wait.event(self.gameObject, "AnimationEvent").name == "step")
                assert(animator.state == "walk" and animator.states == "res://hero.states")
                assert(Wait.event(self.gameObject, "AnimationFinished").clip == "res://walk.anim")
                animator:set("grounded", false)
                animator:set("speed", 1.5)
                assert(Wait.event(self.gameObject, "AnimationEvent").clip == "res://walk.anim")
                assert(animator.state == "jump")
                animator:set("grounded", true)
                animator:trigger("wave")
                Wait.frame()  -- animations move on after this
                Wait.frame()
                assert(animator.state == "walk")
                assert(not pcall(animator.play, animator, "res://walk.anim"))
                print("done")
            end)
        end
        return Test)lua");
    game.finish(40);
}

TEST_CASE("scripts save tables and read them again") {
    Game game(R"lua(
        local Test = {}
        function Test:OnStart()
            assert(Save.read("slot1") == nil and #Save.list() == 0)
            assert(Save.write("slot1", { level = 3, time = 1.5, name = "Ana", position = Vec2(4, 2),
                                         items = { "key", { count = 2 } }, tint = Color("#FF8000FF") }))
            local data, info = Save.read("slot1")
            assert(math.type(data.level) == "integer" and data.level == 3 and data.time == 1.5 and data.name == "Ana")
            assert(data.position == Vec2(4, 2) and data.items[1] == "key" and data.items[2].count == 2)
            assert(data.tint == Color("#FF8000FF"))
            assert(info.version == 3 and not info.recovered and math.abs(info.time - os.time()) < 60)
            assert(Save.list()[1].name == "slot1")

            local function refuses(data, text)
                local ok, message = pcall(Save.write, "slot1", data)
                assert(not ok and message:find(text, 1, true), message)
            end
            refuses({ player = { body = self.gameObject } }, "\"player.body\" is a GameObject")
            refuses({ list = { 1, print } }, "\"list[2]\" is a function")
            refuses({ me = self }, "\"me\" is a script")
            refuses({ 1, 2, x = 3 }, "the table has the key x")
            refuses({ holes = { [1] = true, [3] = true } }, "Keys must all be text")
            refuses({ odd = { [true] = 1 } }, "\"odd\" has the key true")
            local loop = { inner = {} }
            loop.inner.outer = loop
            refuses(loop, "\"inner.outer\" contains itself")
            assert(not pcall(Save.write, "slot1", 5))
            assert(not pcall(Save.write, "slot 1", {}))
            local shared = { 1 }
            assert(Save.write("slot2", { a = shared, b = shared }))
            assert(Save.read("slot1").level == 3)

            assert(Save.delete("slot1") and Save.read("slot1") == nil)
            print("done")
        end
        return Test)lua");
    game.finish(3);
}

TEST_CASE("scripts change the window and the cursor") {
    Game game(R"lua(
        local Test = {}
        function Test:OnStart()
            assert(Window.cursor() == "visible" and not Window.isFullscreen())
            Window.setCursor("autoHide")
            assert(Window.cursor() == "autoHide")
            assert(not pcall(Window.setCursor, "gone"))
            Window.setFullscreen(true)
            assert(Window.isFullscreen())
            Window.setFullscreen(false)
            assert(not Window.isFullscreen())
            Window.setCursor("hidden")
            assert(Window.vsync() and Window.maxFps() == 0)
            Window.setVsync(false)
            Window.setMaxFps(120)
            assert(not Window.vsync() and Window.maxFps() == 120)
            assert(not pcall(Window.setMaxFps, -1))
            Window.setMaxFps(0)
            assert(Window.maxFps() == 0)
            print("done")
        end
        return Test)lua");
    game.finish(3);
}

TEST_CASE("scripts change the materials and the effects of a game") {
    HeadlessOptions options = Game::options(R"lua(
        local Test = {}
        function Test:OnStart()
            local glow = "res://glow.material"
            for _, name in ipairs({ "SpriteRenderer", "TextRenderer", "UIImage", "Tilemap" }) do
                local component = self.gameObject:addComponent(name)
                assert(component.material == nil)
                assert(not pcall(component.setValue, component, "strength", 1))
                component.material = glow
                assert(component.material == glow, name)
                component:setValue("strength", 0.5)
                component:setValue("offset", Vec2(1, 2))
                component:setValue("color", Color("#FF0000FF"))
                component:setValue("color", { 1, 0, 0, 1 })
                local ok, message = pcall(component.setValue, component, "strenght", 1)
                assert(not ok and message:find("strenght", 1, true), message)
                assert(not pcall(component.setValue, component, "strength", Vec2(1, 2)))
                component:clearValues()
            end
            local camera = Scene.find("Camera"):getComponent("Camera")
            assert(#camera.effects == 0)
            camera.effects = { "res://wave.material" }
            assert(#camera.effects == 1)
            print("done")
        end
        return Test)lua");
    options.files["glow.hlsl"] = "#include \"mutt/sprite.hlsli\"\nfloat strength;\nfloat2 offset;\nfloat4 color;\n"
                                 "float4 shade(Sprite sprite) { return color * strength + offset.x; }\n";
    options.files["glow.material"] = R"({"format": "mutt.material", "version": 1, "shader": {"path": "res://glow.hlsl"}})";
    options.files["wave.hlsl"] =
        "#include \"mutt/screen.hlsli\"\nfloat4 shade(float2 uv) { return sampleScreen(uv + sin(time)); }\n";
    options.files["wave.material"] = R"({"format": "mutt.material", "version": 1, "shader": {"path": "res://wave.hlsl"}})";
    HeadlessEngine engine(std::move(options));
    engine.loadScene("res://test.scene");

    engine.run(5);

    CHECK(engine.log().contains("done"));
    for (const auto& message : engine.log().messages()) {
        if (message.severity >= beagle::Severity::Warning) {
            FAIL_CHECK(message.text);
        }
    }
}

TEST_CASE("scripts control particles and lights") {
    Game game(R"lua(
        local Test = {}
        function Test:OnStart()
            local emitter = self.gameObject:addComponent("ParticleEmitter")
            emitter.playOnStart = false
            emitter.loop = false
            emitter.rate = 0
            emitter.burst = 4
            emitter.duration = 0.05
            emitter.lifetime = Vec2(0.05, 0.1)
            emitter.shape = "circle"
            emitter.space = "local"
            emitter.blend = "add"
            emitter.regions = { Rect(0, 0, 8, 8), Rect(8, 0, 8, 8) }
            emitter.colors = { Color("#FFFFFF"), Color("#FF000000") }
            assert(not pcall(function() emitter.colors = {} end))
            assert(not emitter:isAlive())
            self:start(function()
                emitter:play()
                assert(emitter:isAlive())
                local event = Wait.event(self.gameObject, "ParticlesFinished")
                assert(event.emitter == emitter and not emitter:isAlive())
                emitter:emit(3)
                assert(emitter:isAlive())
                emitter:clear()
                assert(not emitter:isAlive())
                emitter:play()
                emitter:stop()
                assert(not emitter:isAlive())
                print("done")
            end)

            local lamp = self.gameObject:addComponent("PointLight")
            lamp.color = Color("#FF8000")
            lamp.radius, lamp.falloff, lamp.intensity = 3, 2, 1.5
            assert(#lamp.layers == 0)
            lamp.layers = { "default" }
            assert(lamp.layers[1] == "default")
            local moon = self.gameObject:addComponent("AmbientLight")
            moon.color, moon.intensity = Color("#4060FF"), 0.3
        end
        return Test)lua");
    game.finish(30);
}

TEST_CASE("scripts choose the language and fill in a text field") {
    HeadlessOptions options = Game::options(R"lua(
        local Test = {}
        function Test:OnStart()
            assert(#Text.languages() == 2 and Text.languages()[2] == "de")
            assert(Text.language() == "en" and Text.get("start") == "Start")
            assert(Text.get("bones", { count = 3 }) == "3 bones")
            local menu = Scene.createObject("Menu")
            menu:addComponent("Canvas")
            local label = Scene.createObject("Label", menu)
            label:addComponent("UIText")
            local localized = label:addComponent("LocalizedText", { key = "bones" })
            localized:setValues({ count = 1 })
            World.subscribe(self, "LanguageChanged", function(_, e) print("now " .. e.language) end)

            local object = Scene.createObject("Name", menu)
            object:addComponent("UIText")
            local field = object:addComponent("UITextField", { placeholder = "Name", maxLength = 8 })
            assert(field.text == "" and field.interactable and not field.password)
            field.text = "Rex"
            field.caretColor, field.selectionColor = Color("#000000"), Color("#0000FF80")
            field.up, field.down, field.left, field.right = nil, nil, nil, nil
            object:subscribe(self, "TextChanged", function(_, e) print("changed " .. e.field.text) end)
            object:subscribe(self, "TextSubmitted", function(_, e)
                print("submitted " .. e.field.text)
                Text.setLanguage("de")
                self:start(function()
                    Wait.frame()
                    assert(label:getComponent("UIText").text == "1 Knochen")
                    assert(not pcall(Text.setLanguage, "fr"))
                    print("done")
                end)
            end)
            UI.focus(object)
        end
        return Test)lua");
    const std::string marker = "\"sections\": {";
    std::string& project = options.files["project.mutt"];
    project.insert(project.find(marker) + marker.size(),
                   R"("localization": {"default": "en", "languages": {"en": {"path": "res://en.strings"},
                                                                      "de": {"path": "res://de.strings"}}},)");
    options.files["en.strings"] =
        R"({"format": "mutt.strings", "version": 1, "strings": {"start": "Start", "bones": "{count} bones"}})";
    options.files["de.strings"] =
        R"({"format": "mutt.strings", "version": 1, "strings": {"start": "Los", "bones": "{count} Knochen"}})";
    HeadlessEngine engine(std::move(options));
    engine.loadScene("res://test.scene");
    engine.run(3);
    const auto tapEnter = [&] {
        engine.press("key:Enter");
        engine.run(1);
        engine.release("key:Enter");
        engine.run(2);
    };
    tapEnter();
    engine.platform().push(newfoundland::TextInputEvent{"!"});
    engine.run(1);
    tapEnter();
    engine.run(3);

    for (const char* expected : {"changed Rex!", "submitted Rex!", "now de", "done"}) {
        INFO(expected);
        CHECK(engine.log().contains(expected));
    }
    for (const auto& message : engine.log().messages()) {
        if (message.severity >= beagle::Severity::Warning) {
            FAIL_CHECK(message.text);
        }
    }
}
