#include "animation_fixture.h"

using namespace mutt;
using namespace mutt::poodle;
using namespace mutt::poodle::test;

TEST_CASE("a clip with different durations shows the right frame at each time") {
    Animation scene;
    Animator& animator = scene.animator(scene.clip("a.anim", {"0.125", "0.25", "0.125"}, true));
    scene.begin();
    std::vector<int> frames{shown(animator)};
    for (int i = 0; i < 8; ++i) {
        scene.frame(0.0625f);
        frames.push_back(shown(animator));
    }
    CHECK(frames == std::vector<int>{0, 0, 1, 1, 1, 1, 2, 2, 0});
}

TEST_CASE("the frame rate does not change what is shown") {
    const int rate = GENERATE(30, 60, 144);
    Animation scene;
    Animator& animator = scene.animator(scene.clip("a.anim", {"0.13", "0.27", "0.21"}, true));
    scene.begin();
    // 7.61 / 0.61 leaves 0.29 seconds, which is in the second frame. Nearby times are as well.
    const int steps = static_cast<int>(7.61 * rate);
    for (int i = 0; i < steps; ++i) {
        scene.frame(1.0f / static_cast<float>(rate));
    }
    CHECK(shown(animator) == 1);
}

TEST_CASE("one long frame skips to where the clip should be") {
    Animation scene;
    Animator& animator = scene.animator(scene.clip("a.anim", {"0.1", "0.1", "0.1", "0.1"}, true));
    scene.begin();
    scene.frame(0.85f);
    CHECK(shown(animator) == 0);
    scene.frame(0.25f);
    CHECK(shown(animator) == 3);
}

TEST_CASE("a clip without looping ends on its last frame") {
    Animation scene;
    Animator& animator = scene.animator(scene.clip("a.anim", {"0.1", "0.1"}, false));
    scene.begin();
    CHECK(animator.isPlaying());
    scene.frame(5);
    CHECK(shown(animator) == 1);
    CHECK_FALSE(animator.isPlaying());
    REQUIRE(animator.play(animator.clip()).ok());  // does not restart
    scene.frame(0.05f);
    CHECK_FALSE(animator.isPlaying());
    CHECK(shown(animator) == 1);
    animator.restart();
    scene.frame(0.05f);
    CHECK(animator.isPlaying());
    CHECK(shown(animator) == 0);
}

TEST_CASE("looping can be overridden") {
    Animation scene;
    Animator& animator = scene.animator(scene.clip("a.anim", {"0.1", "0.1"}, false));
    animator.setLoop(true);
    scene.begin();
    scene.frame(0.25f);
    CHECK(animator.isPlaying());
    CHECK(shown(animator) == 0);
    animator.setLoop(false);
    scene.frame(0.25f);
    CHECK_FALSE(animator.isPlaying());
}

TEST_CASE("speed changes how fast time passes") {
    Animation scene;
    Animator& animator = scene.animator(scene.clip("a.anim", {"0.1", "0.1", "0.1"}, true));
    REQUIRE(animator.setSpeed(2).ok());
    scene.begin();
    scene.frame(0.06f);
    CHECK(shown(animator) == 1);
    REQUIRE(animator.setSpeed(0).ok());
    scene.frame(1);
    CHECK(shown(animator) == 1);
    CHECK(animator.isPlaying());
    CHECK_FALSE(animator.setSpeed(-1).ok());
    CHECK(animator.speed() == 0);
}

TEST_CASE("a new clip begins with its first frame, and the same one continues") {
    Animation scene;
    const auto first = scene.clip("a.anim", {"0.1", "0.1"}, true);
    const auto second = scene.clip("b.anim", {"0.1", "0.1", "0.1"}, true);
    Animator& animator = scene.animator(first);
    scene.begin();
    scene.frame(0.15f);
    REQUIRE(animator.play(first).ok());
    scene.frame(0.01f);
    CHECK(shown(animator) == 1);
    REQUIRE(animator.play(second).ok());
    scene.frame(0.15f);  // the frame in which it starts
    CHECK(shown(animator) == 0);
    scene.frame(0.15f);
    CHECK(shown(animator) == 1);
    CHECK_FALSE(animator.play({}).ok());
}

TEST_CASE("stopping keeps the current frame, and playing continues from there") {
    Animation scene;
    Animator& animator = scene.animator(scene.clip("a.anim", {"0.1", "0.1", "0.1"}, true));
    scene.begin();
    scene.frame(0.15f);
    animator.stop();
    scene.frame(1);
    CHECK_FALSE(animator.isPlaying());
    CHECK(shown(animator) == 1);
    REQUIRE(animator.play(animator.clip()).ok());
    scene.frame(0.1f);
    CHECK(shown(animator) == 2);
}

TEST_CASE("an animator that does not play on start shows its first frame") {
    Animation scene;
    Animator& animator = scene.animator(scene.clip("a.anim", {"0.1", "0.1"}, true));
    animator.setPlayOnStart(false);
    scene.begin();
    scene.frame(0.15f);
    CHECK_FALSE(animator.isPlaying());
    CHECK(shown(animator) == 0);
}

TEST_CASE("a pause stops animations except on marked objects") {
    Animation scene;
    const auto clip = scene.clip("a.anim", {"0.1", "0.1"}, true);
    Animator& normal = scene.animator(clip);
    Animator& marked = scene.animator(clip);
    marked.gameObject().setRunWhilePaused(true);
    scene.begin();
    scene.frame(0.15f, true);
    CHECK(shown(normal) == 0);
    CHECK(shown(marked) == 1);
}

TEST_CASE("an animator brings its sprite and keeps it") {
    Animation scene;
    auto* animator = scene.world->scene().createObject("Lonely")->addComponent<Animator>();
    REQUIRE(animator->setClip(scene.clip("a.anim", {"0.1", "0.1"}, true)).ok());
    scene.begin();
    CHECK(shown(*animator) == 0);
    CHECK_FALSE(animator->gameObject().getComponent<dalmatian::SpriteRenderer>()->destroy().ok());
}

TEST_CASE("an animation shows the new frames after its clip was changed on disk, even if it has stopped") {
    Animation scene;
    Animator& animator = scene.animator(scene.clip("walk.anim", {"0.1", "0.1", "0.1"}, false));
    scene.begin();
    scene.frame(1.0f);
    CHECK(shown(animator) == 2);
    scene.clip("walk.anim", {"0.1", "0.1"}, false);
    scene.frame(0.1f);
    CHECK(shown(animator) == 1);
}
