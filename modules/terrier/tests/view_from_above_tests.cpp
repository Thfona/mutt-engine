#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <optional>

#include "mutt/corgi/game_object.h"
#include "mutt/dalmatian/rendering_service.h"
#include "mutt/dalmatian/sprite_renderer.h"
#include "mutt/terrier/headless_engine.h"

// Games that show the world from above. See docs/specs/dalmatian.md §7.7.

using namespace mutt;
using namespace mutt::terrier;

TEST_CASE("a character passes in front of a tree at the same place at 30 and 144 FPS") {
    HeadlessOptions options;
    options.files = {{"project.mutt", R"({"format": "mutt.project", "version": 1, "name": "Test", "sections": {
                          "rendering": {"layers": [{"name": "default", "sort": "vertical"}]},
                          "physics": {"gravity": [0, 0]}}})"},
                     {"level.scene", R"({"format": "mutt.scene", "version": 1, "objects": [
                         {"id": "0000000000000001", "name": "Tree", "components": [
                             {"id": "0000000000000002", "type": "SpriteRenderer",
                              "properties": {"region": [0, 0, 96, 192], "sortOffset": [0, -2.5]}}]},
                         {"id": "0000000000000003", "name": "Character", "transform": {"position": [0, 0]},
                          "components": [
                             {"id": "0000000000000004", "type": "SpriteRenderer", "properties": {"region": [0, 0, 32, 32]}},
                             {"id": "0000000000000005", "type": "Rigidbody",
                              "properties": {"type": "kinematic", "velocity": [0, -1.7]}}]}]})"}};
    HeadlessEngine game(std::move(options));
    for (const double rate : {30.0, 144.0}) {
        CAPTURE(rate);
        corgi::World& world = game.loadScene("res://level.scene");
        for (const char* name : {"Tree", "Character"}) {
            // Any picture will do, so this is the one for missing files.
            game.find(name)->getComponent<dalmatian::SpriteRenderer>()->setSprite(
                world.assets().load<dalmatian::Texture>("res://missing.png"));
        }
        std::optional<float> passed;
        for (int frame = 0; frame < static_cast<int>(rate * 2.0) && !passed; ++frame) {
            game.run(1, 1.0 / rate);
            const Vec2 place = game.find("Character")->transform().position();
            const auto drawn = world.service<dalmatian::RenderingService>()->drawnIn({place.x, place.y, 0, 0});
            REQUIRE(drawn.size() == 2);
            const bool inFront = world.find(drawn[0])->name() == "Character";
            CHECK(inFront == (place.y < -2.5f));
            if (inFront) {
                passed = place.y;
            }
        }
        // Within the distance of one frame at 30 FPS.
        REQUIRE(passed);
        CHECK(*passed == Catch::Approx(-2.5f).margin(1.7f / 30.0f + 0.001f));
    }
}
