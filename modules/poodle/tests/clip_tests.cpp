#include "animation_fixture.h"

using namespace mutt;
using namespace mutt::poodle;
using namespace mutt::poodle::test;

TEST_CASE("a clip knows which frame to show at each time") {
    Animation scene;
    const auto clip = scene.clip("run.anim", {"0.1", "0.25", "0.05"}, true);
    REQUIRE(clip);
    CHECK(clip->loop());
    CHECK(clip->texture().path() == "res://hero.png");
    REQUIRE(clip->frames().size() == 3);
    CHECK(clip->frameAt(0.0).region.x == 0);
    CHECK(clip->frameAt(0.09).region.x == 0);
    CHECK(clip->frameAt(0.1).region.x == 16);
    CHECK(clip->frameAt(0.34).region.x == 16);
    CHECK(clip->frameAt(0.36).region.x == 32);
    CHECK(clip->frameAt(9.0).region.x == 32);
}

TEST_CASE("mistakes in a clip are reported") {
    const auto [entries, message] = GENERATE(table<std::string, std::string>({
        {R"("frames": [{"region": [0, 0, 1, 1], "duration": 1}])", "no \"texture\""},
        {R"("texture": {"path": "res://hero.png"})", "at least one frame"},
        {R"("texture": {"path": "res://hero.png"}, "frames": [])", "at least one frame"},
        {R"("texture": {"path": "res://hero.png"}, "loop": 1, "frames": [])", "loop must be"},
        {R"("texture": {"path": "res://hero.png"}, "frames": [{"region": [0, 0, 1, 1], "duration": 0}])",
         "frame 1: duration must be"},
        {R"("texture": {"path": "res://hero.png"}, "frames": [{"region": [0, 0, 1], "duration": 1}])",
         "frame 1: region must be four numbers"},
        {R"("texture": {"path": "res://hero.png"}, "frames": [{"region": [0, 0, 0, 1], "duration": 1}])",
         "region must be an area"},
    }));
    Animation scene;
    scene.write("bad.anim", R"({"format": "mutt.anim", "version": 1, )" + entries + "}");
    CHECK_FALSE(scene.assets->load<Clip>("res://bad.anim"));
    REQUIRE(scene.log->errorCount() == 1);
    std::string text;
    for (const auto& entry : scene.log->messages()) {
        text += entry.text;
    }
    CHECK_THAT(text, Catch::Matchers::ContainsSubstring(message));
}
