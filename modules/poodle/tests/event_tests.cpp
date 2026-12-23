#include <algorithm>

#include "animation_fixture.h"

using namespace mutt;
using namespace mutt::poodle;
using namespace mutt::poodle::test;
using Names = std::vector<std::string>;

TEST_CASE("an event is sent once per pass at every frame rate") {
    const int rate = GENERATE(10, 30, 144);
    CAPTURE(rate);
    Animation scene;
    Animator& animator = scene.animator(scene.clip("a.anim", {"0.13", "0.27", "0.21"}, true, {"", "step", "land"}));
    const Heard heard(animator);
    scene.begin();
    // 0.61 seconds a pass. After six seconds, the last frame of the tenth has begun.
    for (int i = 0; i < rate * 6; ++i) {
        scene.frame(1.0f / static_cast<float>(rate));
    }
    CHECK(std::ranges::count(heard.names, "step") == 10);
    CHECK(std::ranges::count(heard.names, "land") == 10);
}

TEST_CASE("a slow frame sends the events of all skipped frames in order") {
    Animation scene;
    Animator& animator = scene.animator(scene.clip("a.anim", {"0.25", "0.25"}, true, {"a", "b"}));
    const Heard heard(animator);
    scene.begin();
    CHECK(heard.names == Names{"a"});
    scene.frame(1.25f);
    CHECK(heard.names == Names{"a", "b", "a", "b", "a", "b"});
}

TEST_CASE("a clip without looping announces its end once") {
    Animation scene;
    Animator& animator = scene.animator(scene.clip("a.anim", {"0.25", "0.25"}, false, {"a", "b"}));
    const Heard heard(animator);
    scene.begin();
    scene.frame(3);
    scene.frame(3);
    CHECK(heard.names == Names{"a", "b", "end of res://a.anim"});
    animator.restart();
    scene.frame(0);
    CHECK(heard.names == Names{"a", "b", "end of res://a.anim", "a"});
}

TEST_CASE("the event of the first frame waits until the clip plays") {
    Animation scene;
    Animator& animator = scene.animator(scene.clip("a.anim", {"0.25", "0.25"}, true, {"a"}));
    animator.setPlayOnStart(false);
    const Heard heard(animator);
    scene.begin();
    scene.frame(1);
    CHECK(heard.names.empty());
    REQUIRE(animator.play(animator.clip()).ok());
    scene.frame(0.125f);
    CHECK(heard.names == Names{"a"});
    animator.stop();
    scene.frame(0.125f);
    REQUIRE(animator.play(animator.clip()).ok());
    scene.frame(0);
    CHECK(heard.names == Names{"a"});
}

TEST_CASE("events are sent after every animator has moved on") {
    Animation scene;
    Animator& first = scene.animator(scene.clip("a.anim", {"0.25", "0.25"}, true, {"", "b"}));
    Animator& second = scene.animator(scene.clip("b.anim", {"0.25", "0.25"}, true));
    int seen = -1;
    first.gameObject().events().subscribe<AnimationEvent>(first, [&](const AnimationEvent&) { seen = shown(second); });
    scene.begin();
    scene.frame(0.25f);
    CHECK(seen == 1);
}

TEST_CASE("a very short clip does not hold up the game") {
    Animation scene;
    Animator& animator = scene.animator(scene.clip("a.anim", {"0.000001"}, true, {"a"}));
    const Heard heard(animator);
    scene.begin();
    scene.frame(1);
    CHECK(heard.names.size() <= 101);
}
