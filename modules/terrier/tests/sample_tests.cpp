#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <optional>

#include "mutt/boxer/character_controller.h"
#include "mutt/boxer/physics_service.h"
#include "mutt/corgi/game_object.h"
#include "mutt/dachshund/tilemap.h"
#include "mutt/dalmatian/font.h"
#include "mutt/terrier/headless_engine.h"

using namespace mutt;
using namespace mutt::terrier;

namespace {

// Both have the same level. One was written by hand, and the other one was made with the editor.
HeadlessOptions platformer(const std::string& folder = "platformer") {
    HeadlessOptions options;
    options.copyOf = std::string(MUTT_SAMPLES_FOLDER) + "/" + folder;
    return options;
}

// Runs to the right, jumps before walls and gaps, and stops in the air above the last tile before a gap. It uses
// nothing but input. Returns the frames until the scene changed, or nothing if it took too long.
std::optional<int> playLevel(HeadlessEngine& engine, const std::string& right, const std::string& jump) {
    bool running = false;
    bool jumping = false;
    const auto hold = [&](bool& held, const std::string& input, bool wanted) {
        if (held != wanted) {
            wanted ? engine.press(input) : engine.release(input);
            held = wanted;
        }
    };
    for (int frame = 0; frame < 60 * 60; ++frame) {
        const corgi::GameObject* player = engine.find("Player");
        const auto* ground = engine.find("Ground")->getComponent<dachshund::Tilemap>();
        const auto [x, y] = ground->worldToCell(player->transform().worldPosition());
        const auto solid = [&](int column, int row) { return ground->getTile(column, row) >= 0; };
        const auto landing = [&](int column) { return solid(column, y - 1) || solid(column, y - 2) || solid(column, y - 3); };
        const auto* body = player->getComponent<boxer::CharacterController>();
        const bool grounded = body->grounded();
        const bool falling = !grounded && body->lastResult().velocity.y < 0;
        hold(running, right, !(falling && landing(x) && !landing(x + 1)));
        hold(jumping, jump, grounded ? (solid(x + 1, y) || !solid(x + 1, y - 1)) && !jumping : jumping);
        engine.run(1);
        if (engine.world().scene().path() != "res://scenes/level1.scene") {
            return frame;
        }
    }
    return std::nullopt;
}

}  // namespace

TEST_CASE("the sample games can be completed with the keyboard and with a gamepad") {
    const bool gamepad = GENERATE(false, true);
    const std::string folder = GENERATE("platformer", "platformer_editor");
    INFO(folder);
    HeadlessEngine engine(platformer(folder));
    engine.loadScene("res://scenes/level1.scene");
    const auto frames = gamepad ? playLevel(engine, "pad:LeftStickX", "pad:South") : playLevel(engine, "key:D", "key:Space");
    CHECK(frames);
    CHECK(engine.world().scene().path() == "res://scenes/home.scene");
    engine.run(60);
    CHECK_FALSE(engine.world().scene().findAll("Trophy").empty());
    CHECK(engine.log().errorCount() == 0);
    CHECK(engine.log().warningCount() == 0);
}

TEST_CASE("the player of the sample starts over after a fall") {
    HeadlessEngine engine(platformer());
    engine.loadScene("res://scenes/level1.scene");
    engine.run(30);
    const Vec2 start = engine.find("Player")->transform().worldPosition();
    engine.find("Player")->transform().teleport({19.5f, 1});
    engine.run(90);
    CHECK(distance(engine.find("Player")->transform().worldPosition(), start) < 0.1f);
}

TEST_CASE("the assets of the sample load") {
    HeadlessEngine engine(platformer());
    const auto font = engine.engine().assets().load<dalmatian::Font>("res://fonts/Silkscreen-Regular.ttf");
    REQUIRE(font);
    CHECK(font->bytes()->size() == 32220);
    engine.loadScene("res://scenes/home.scene");
    engine.run(10);
    CHECK(engine.log().errorCount() == 0);
}

TEST_CASE("the level of the sample as it was saved in version 1 still loads, with the same content") {
    HeadlessEngine engine(platformer());
    engine.loadScene("res://scenes/level1.scene");
    const auto current = corgi::writeScene(engine.world().scene());
    const auto old = engine.platform().files().readText(MUTT_SOURCE_FOLDER "/modules/terrier/tests/old_files/level_version1.scene");
    REQUIRE(old.ok());

    REQUIRE(engine.world().loadSceneText(*old, "res://old.scene").ok());

    CHECK(*corgi::writeScene(engine.world().scene()) == *current);
}
