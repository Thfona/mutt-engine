#include "rendering_fixture.h"

using namespace mutt;
using namespace mutt::dalmatian;
using namespace mutt::dalmatian::test;

namespace {

struct Scene : Rendering<NullGpuDevice> {
    Scene() : Rendering(std::make_unique<NullGpuDevice>()) { gpu->setWindowSize({1600, 800}); }
    ScreenService& screen() { return *world->service<ScreenService>(); }
};

bool near(Vec2 a, Vec2 b, float tolerance = 1e-3f) { return distance(a, b) <= tolerance; }

}  // namespace

TEST_CASE("screen and world positions convert to each other") {
    Scene scene;
    scene.camera({100, 50}).setHeight(10);  // 20 units wide
    scene.frame();
    const ScreenService& screen = scene.screen();
    CHECK(screen.size() == Vec2{1600, 800});
    CHECK(near(screen.toWorld({800, 400}), {100, 50}));
    CHECK(near(screen.toWorld({0, 0}), {90, 55}));
    CHECK(near(screen.fromWorld({110, 45}), {1600, 800}));
    CHECK(near(screen.fromWorld(screen.toWorld({123, 456})), {123, 456}, 0.05f));
}

TEST_CASE("a rotated view converts positions both ways") {
    const View view{{3, 4}, 10, 90};
    // The right edge of the screen is up in the world.
    CHECK(near(view.toWorld({200, 50}, {200, 100}), {3, 14}));
    CHECK(near(view.toScreen({3, 14}, {200, 100}), {200, 50}));
    const Vec2 clip = view.toClip({200, 100}).transformPoint({3, 14});
    CHECK(near(clip, {1, 0}));
}

TEST_CASE("the active camera with the highest priority is used") {
    Scene scene;
    Camera& first = scene.camera({1, 0});
    Camera& second = scene.camera({2, 0});
    scene.frame();
    CHECK(scene.screen().camera() == first.handle());
    second.setPriority(1);
    CHECK(scene.screen().camera() == second.handle());
    second.setEnabled(false);
    scene.frame();
    CHECK(scene.screen().camera() == first.handle());
}

TEST_CASE("without a camera the screen is cleared and one warning is logged") {
    Scene scene;
    scene.frame();
    scene.frame();
    REQUIRE(scene.gpu->passes().size() == 1);
    CHECK(scene.gpu->passes()[0].clear == Color::black());
    CHECK(scene.log->count(beagle::Severity::Warning) == 1);
    CHECK_FALSE(scene.screen().camera());
}

TEST_CASE("a camera clears the screen with its background") {
    Scene scene;
    scene.camera().setBackground({0.5f, 0.25f, 1, 1});
    scene.frame();
    CHECK(scene.gpu->passes().at(0).clear == Color{0.5f, 0.25f, 1, 1});
}

TEST_CASE("moving the camera does not change world positions") {
    Scene scene;
    GameObject& object = scene.object("Object", {3, 4});
    Camera& camera = scene.camera();
    camera.transform().setPosition({50, 60});
    scene.frame();
    CHECK(object.transform().worldPosition() == Vec2{3, 4});
}

TEST_CASE("a followed object at constant speed stays still on screen at 144 FPS") {
    Scene scene;
    GameObject& target = scene.object("Target");
    target.transform().setFixedStepMover(true);
    Camera& camera = scene.camera({0, 0});
    camera.setFollow(target.handle());
    camera.setFollowOffset({1, 2});

    // 60 fixed steps per second at 7.3 units per second, drawn 144 times per second.
    double accumulator = 0.0;
    int steps = 0;
    std::vector<Vec2> positions;
    for (int frame = 0; frame < 300; ++frame) {
        accumulator += 1.0 / 144.0;
        while (accumulator >= 1.0 / 60.0) {
            accumulator -= 1.0 / 60.0;
            target.transform().setPosition({static_cast<float>(++steps) * 7.3f / 60.0f, 0});
            target.transform().recordFixedPose();
        }
        const auto alpha = static_cast<float>(accumulator * 60.0);
        scene.frame(alpha);
        positions.push_back(scene.screen().fromWorld(target.transform().renderMatrix(alpha).translation));
    }
    CHECK(positions.back().x == Approx(800 - 80).margin(0.01));
    for (const Vec2 position : positions) {
        REQUIRE(near(position, positions.front(), 0.05f));
    }
}

TEST_CASE("a camera follows nothing once its target is gone") {
    Scene scene;
    GameObject& target = scene.object("Target", {5, 5});
    Camera& camera = scene.camera();
    camera.setFollow(target.handle());
    scene.frame();
    CHECK(camera.transform().worldPosition() == Vec2{5, 5});
    target.destroy();
    scene.frame();
    scene.frame();
    CHECK(camera.transform().worldPosition() == Vec2{5, 5});
}
