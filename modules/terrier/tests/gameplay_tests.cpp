#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "mutt/boxer/rigidbody.h"
#include "mutt/corgi/game_object.h"
#include "mutt/dalmatian/camera.h"
#include "mutt/dalmatian/image.h"
#include "mutt/dalmatian/render_list.h"
#include "mutt/terrier/headless_engine.h"

using namespace mutt;
using namespace mutt::terrier;
using Catch::Approx;

namespace {

constexpr const char* project = R"({"format": "mutt.project", "version": 1, "name": "Test", "sections": {
  "input": {"actions": {
    "jump": {"type": "button", "bindings": ["key:Space"]},
    "move": {"type": "axis", "bindings": [{"negative": "key:A", "positive": "key:D"}]}}}}})";

std::string scene(const std::string& objects) {
    return R"({"format": "mutt.scene", "version": 1, "objects": [)" + objects + "]}";
}

std::string square() {
    dalmatian::Image image{{32, 32}, std::vector<std::byte>(std::size_t{32} * 32 * 4, std::byte{255})};
    const auto bytes = dalmatian::encodePng(image);
    REQUIRE(bytes.ok());
    return {reinterpret_cast<const char*>(bytes->data()), bytes->size()};
}

constexpr const char* ground = R"({"id": "0000000000000001", "name": "Ground", "transform": {"position": [0, -1]},
  "components": [{"id": "0000000000000011", "type": "BoxCollider", "properties": {"size": [100, 1]}}]})";

}  // namespace

TEST_CASE("a scripted sprite moves, collides, and responds to input") {
    HeadlessOptions options;
    options.files = {
        {"project.mutt", project},
        {"hero.png", square()},
        {"hero.lua", R"lua(
            local Hero = {}
            function Hero:OnCreate()
                self.body = self:getComponent("CharacterController")
                self.velocity = Vec2.zero
                self.landings = 0
                self:subscribe("CollisionBegin", self.onCollision)
            end
            function Hero:OnFixedUpdate(dt)
                local y = self.velocity.y - 20 * dt
                if self.body.grounded and Input.wasPressed("jump") then
                    y = 8
                end
                self.velocity = Vec2(Input.axis("move") * 5, y)
                self.velocity = self.body:move(self.velocity, dt).velocity
            end
            function Hero:onCollision(event)
                if event.other.name == "Ground" then self.landings = self.landings + 1 end
            end
            return Hero)lua"},
        {"level.scene", scene(std::string(ground) + R"(,
            {"id": "0000000000000002", "name": "Wall", "transform": {"position": [4, 1]}, "components": [
              {"id": "0000000000000012", "type": "BoxCollider", "properties": {"size": [1, 4]}}]},
            {"id": "0000000000000003", "name": "Camera", "components": [
              {"id": "0000000000000013", "type": "Camera", "properties": {
                "follow": {"$object": "0000000000000004"}}}]},
            {"id": "0000000000000004", "name": "Hero", "transform": {"position": [0, 1]}, "components": [
              {"id": "0000000000000014", "type": "SpriteRenderer", "properties": {"sprite": {"path": "res://hero.png"}}},
              {"id": "0000000000000015", "type": "CharacterController", "properties": {"size": [0.8, 1]}},
              {"id": "0000000000000016", "type": "Script", "properties": {"script": {"path": "res://hero.lua"}}}]})")}};
    dalmatian::NullGpuDevice gpu;
    options.gpu = &gpu;
    HeadlessEngine engine(std::move(options));
    engine.loadScene("res://level.scene");
    const auto position = [&] { return engine.find("Hero")->transform().worldPosition(); };

    // It falls to the ground, whose top is at -0.5.
    engine.run(60);
    CHECK(position().y == Approx(0.0f).margin(0.01));
    CHECK(position().x == 0.0f);

    engine.press("key:D");
    engine.run(30);
    CHECK(position().x == Approx(2.5f).margin(0.1));
    engine.run(60);
    // The wall starts at 3.5, and half of the character is 0.4 wide.
    CHECK(position().x == Approx(3.1f).margin(0.01));
    engine.release("key:D");

    engine.press("key:Space");
    engine.run(20);
    CHECK(position().y > 1.0f);
    engine.run(60);
    CHECK(position().y == Approx(0.0f).margin(0.01));

    // The sprite and the camera are where the character is.
    REQUIRE_FALSE(gpu.passes().empty());
    CHECK(gpu.passes()[0].vertices.size() == sizeof(dalmatian::SpriteInstance));
    CHECK(engine.find("Camera")->transform().worldPosition().x == Approx(3.1f).margin(0.01));
    CHECK(engine.log().errorCount() == 0);
}

TEST_CASE("a child of a falling body follows it") {
    HeadlessOptions options;
    options.files = {{"level.scene", scene(R"(
        {"id": "0000000000000001", "name": "Body", "transform": {"position": [0, 10], "rotation": 90}, "components": [
          {"id": "0000000000000011", "type": "Rigidbody"},
          {"id": "0000000000000012", "type": "BoxCollider"}]},
        {"id": "0000000000000002", "name": "Child", "parent": "0000000000000001",
         "transform": {"position": [2, 0]}})")}};
    HeadlessEngine engine(std::move(options));
    engine.loadScene("res://level.scene");
    engine.run(30);
    const Vec2 body = engine.find("Body")->transform().worldPosition();
    const Vec2 child = engine.find("Child")->transform().worldPosition();
    CHECK(body.y < 9.0f);
    CHECK(child.x == Approx(body.x).margin(1e-3));
    CHECK(child.y == Approx(body.y + 2.0f).margin(1e-3));
}

TEST_CASE("a script changes a Rigidbody and the body responds") {
    HeadlessOptions options;
    options.files = {{"pusher.lua", R"lua(
        local Pusher = {}
        function Pusher:OnStart()
            local body = self:getComponent("Rigidbody")
            body.gravityScale = 0
            body:applyImpulse(Vec2(3, 0) * body.mass)
        end
        return Pusher)lua"},
                     {"level.scene", scene(R"(
        {"id": "0000000000000001", "name": "Box", "components": [
          {"id": "0000000000000011", "type": "Rigidbody", "properties": {"mass": 2}},
          {"id": "0000000000000012", "type": "BoxCollider"},
          {"id": "0000000000000013", "type": "Script", "properties": {"script": {"path": "res://pusher.lua"}}}]})")}};
    HeadlessEngine engine(std::move(options));
    engine.loadScene("res://level.scene");
    engine.run(60);
    const Vec2 position = engine.find("Box")->transform().worldPosition();
    CHECK(position.x == Approx(3.0f).margin(0.1));
    CHECK(position.y == 0.0f);
    CHECK(engine.log().errorCount() == 0);
}

TEST_CASE("unloading a scene releases its textures") {
    dalmatian::NullGpuDevice gpu;
    HeadlessOptions options;
    options.gpu = &gpu;
    options.files = {{"image.png", square()},
                     {"empty.scene", scene("")},
                     {"level.scene", scene(R"({"id": "0000000000000001", "name": "A", "components": [
          {"id": "0000000000000011", "type": "SpriteRenderer", "properties": {"sprite": {"path": "res://image.png"}}}]})")}};
    HeadlessEngine engine(std::move(options));
    const std::size_t before = gpu.textureCount();
    engine.loadScene("res://level.scene");
    CHECK(gpu.textureCount() == before + 1);
    engine.world().requestScene("res://empty.scene");
    engine.run(1);
    CHECK(gpu.textureCount() == before);
}

TEST_CASE("scripts use physics queries, input, and the screen through the same registry") {
    HeadlessOptions options;
    options.files = {{"project.mutt", project},
                     {"probe.lua", R"lua(
        local Probe = {}
        function Probe:OnUpdate()
            local hit = Physics.raycast(Vec2(0, 5), Vec2(0, -5))
            assert(hit.gameObject.name == "Ground" and math.abs(hit.point.y + 0.5) < 0.01)
            assert(Physics.raycast(Vec2(0, 5), Vec2(0, -5), {ignore = hit.gameObject}) == nil)
            assert(#Physics.overlapPoint(Vec2(0, -1)) == 1)
            assert(Screen.camera() ~= nil and Screen.size() == Vec2(1280, 720))
            assert(Screen.toWorld(Screen.size() / 2):length() < 0.001)
            assert(Input.isDown("jump") == false and Time.fixedDelta > 0)
            Log.info("checked")
        end
        return Probe)lua"},
                     {"level.scene", scene(std::string(ground) + R"(,
        {"id": "0000000000000002", "name": "Probe", "components": [
          {"id": "0000000000000012", "type": "Camera"},
          {"id": "0000000000000013", "type": "Script", "properties": {"script": {"path": "res://probe.lua"}}}]})")}};
    HeadlessEngine engine(std::move(options));
    engine.loadScene("res://level.scene");
    engine.run(3);
    CHECK(engine.log().errorCount() == 0);
    CHECK(engine.log().contains("checked"));
}
