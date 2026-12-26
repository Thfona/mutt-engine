#include "rendering_fixture.h"

using namespace mutt;
using namespace mutt::dalmatian;
using namespace mutt::dalmatian::test;

namespace {

struct Scene : Rendering<NullGpuDevice> {
    explicit Scene(const std::string& settings = "{}") : Rendering(std::make_unique<NullGpuDevice>(), settings) {
        gpu->setWindowSize({1600, 800});
    }
    ScreenService& screen() { return *world->service<ScreenService>(); }
};

// What the player sees, as a box in the world.
Rect shown(Scene& scene) {
    const ScreenLayout layout = scene.service().lastLayout();
    return scene.service().lastView().bounds(layout.picture);
}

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

TEST_CASE("zoom shows a smaller part of the world, and the view turns with the camera") {
    Scene scene;
    Camera& camera = scene.camera({1, 2});
    camera.setZoom(2);
    scene.frame();
    CHECK(shown(scene).height == Approx(5));
    CHECK(shown(scene).width == Approx(10));
    camera.transform().setRotation(90);
    scene.frame();
    CHECK(shown(scene).height == Approx(10));
    // The top of the screen is to the left in the world.
    CHECK(near(scene.screen().toWorld({800, 0}), {-1.5f, 2}));
}

TEST_CASE("the view stays inside its bounds at every zoom and rotation, in every resolution mode") {
    const std::string mode = GENERATE("expand", "letterbox", "integer");
    Scene scene(R"({"resolution": {"size": [320, 180], "mode": ")" + mode + R"("}})");
    Camera& camera = scene.camera();
    const Rect bounds = GENERATE(Rect{-20, -10, 60, 20}, Rect{3.3f, -4.1f, 5.7f, 40}, Rect{-2, -2, 4, 1});
    camera.setBounds(bounds);
    const PixelSize window = GENERATE(PixelSize{1920, 1080}, PixelSize{1920, 1200}, PixelSize{2560, 1080});
    scene.gpu->setWindowSize(window);
    for (const float zoom : {0.1f, 0.7f, 1.0f, 2.0f, 3.4f, 20.0f}) {
        for (const float rotation : {0.0f, 30.0f, 90.0f, 200.0f}) {
            for (const Vec2 position : {Vec2{0, 0}, Vec2{-100, 3}, Vec2{70, -90}, Vec2{5.13f, 0.77f}}) {
                camera.setZoom(zoom);
                camera.transform().setRotation(rotation);
                camera.transform().setPosition(position);
                scene.frame();
                const Rect seen = shown(scene);
                INFO(mode << " zoom " << zoom << " rotation " << rotation << " at " << position.x << ", " << position.y
                          << " shows " << seen.x << ", " << seen.y << ", " << seen.width << ", " << seen.height);
                // One pixel of the world is 1/32 wide.
                const float tolerance = 1e-3f;
                REQUIRE(seen.x >= bounds.x - tolerance);
                REQUIRE(seen.y >= bounds.y - tolerance);
                REQUIRE(seen.max().x <= bounds.max().x + tolerance);
                REQUIRE(seen.max().y <= bounds.max().y + tolerance);
            }
        }
    }
    // The object itself is not moved.
    CHECK(near(camera.transform().worldPosition(), {5.13f, 0.77f}));
}

namespace {

// Follows a target that moves at 6 units per second, stops after one second, and returns the position after each sixth
// of a second.
std::vector<Vec2> followedPath(int framesPerSecond, Vec2 deadZone) {
    Scene scene;
    GameObject& target = scene.object("Target");
    Camera& camera = scene.camera({0, 0});
    camera.setFollow(target.handle());
    camera.setSmoothTime(0.3f);
    camera.setDeadZone(deadZone);
    scene.frame();
    std::vector<Vec2> path;
    for (int frame = 1; frame <= 2 * framesPerSecond; ++frame) {
        const float time = static_cast<float>(frame) / static_cast<float>(framesPerSecond);
        target.transform().setPosition({6 * std::min(time, 1.0f), -3 * std::min(time, 1.0f)});
        corgi::FrameTime step;
        step.delta = 1.0f / static_cast<float>(framesPerSecond);
        scene.world->runPhase(Phase::Camera, step);
        if (frame * 6 % framesPerSecond == 0) {
            path.push_back(camera.transform().worldPosition());
        }
    }
    return path;
}

}  // namespace

TEST_CASE("smoothing follows the same path at 30, 60, and 144 FPS") {
    const auto path = followedPath(60, {});
    REQUIRE(path.size() == 12);
    // The camera lags behind by the distance that the target covers in the smooth time, and then catches up.
    CHECK(path[5].x == Approx(6 - 1.8 * (1 - std::exp(-1 / 0.3))).epsilon(1e-3));
    CHECK(path[11].x == Approx(6).margin(0.08));
    for (const int rate : {30, 144}) {
        const auto other = followedPath(rate, {});
        REQUIRE(other.size() == path.size());
        for (std::size_t i = 0; i < path.size(); ++i) {
            INFO(rate << " FPS, point " << i);
            CHECK(near(path[i], other[i], 1e-3f));
        }
    }
}

TEST_CASE("smoothing with a dead zone follows nearly the same path at every frame rate") {
    const auto path = followedPath(30, {2, 2});
    const auto other = followedPath(144, {2, 2});
    REQUIRE(path.size() == other.size());
    for (std::size_t i = 0; i < path.size(); ++i) {
        CHECK(near(path[i], other[i], 0.02f));
    }
}

TEST_CASE("a target moves in the dead zone without moving the camera") {
    Scene scene;
    GameObject& target = scene.object("Target");
    Camera& camera = scene.camera();
    camera.setFollow(target.handle());
    camera.setDeadZone({4, 2});
    scene.frame();
    target.transform().setPosition({1.9f, -0.9f});
    scene.frame();
    CHECK(near(camera.transform().worldPosition(), {0, 0}));
    target.transform().setPosition({3, -1.5f});
    scene.frame();
    CHECK(near(camera.transform().worldPosition(), {1, -0.5f}));
    // Going back does not move it until the other side is reached.
    target.transform().setPosition({-0.9f, 0});
    scene.frame();
    CHECK(near(camera.transform().worldPosition(), {1, -0.5f}));

    // The area turns with the camera, so it is now higher than wide in the world.
    camera.transform().setRotation(90);
    target.transform().setPosition({1, 1.4f});
    scene.frame();
    CHECK(near(camera.transform().worldPosition(), {1, -0.5f}));
}

TEST_CASE("a camera jumps when it is told to, when its target is teleported, and when the scene changes") {
    Scene scene;
    GameObject& target = scene.object("Target", {5, 0});
    Camera& camera = scene.camera();
    camera.setFollow(target.handle());
    camera.setSmoothTime(1);
    const auto frame = [&] {
        corgi::FrameTime time;
        time.delta = 1.0f / 60.0f;
        scene.world->runPhase(Phase::Start, time);
        scene.world->runPhase(Phase::Structure, time);
        scene.world->runPhase(Phase::Camera, time);
        return camera.transform().worldPosition();
    };
    CHECK(near(frame(), {5, 0}));  // the first time

    target.transform().setPosition({10, 0});
    CHECK(frame().x < 6);
    camera.snap();
    CHECK(near(frame(), {10, 0}));
    target.transform().teleport({-50, 8});
    CHECK(near(frame(), {-50, 8}));

    // Another target is approached smoothly.
    GameObject& other = scene.object("Other", {0, 8});
    camera.setFollow(other.handle());
    CHECK(frame().x < -45);

    REQUIRE(other.setPersistent(true).ok());
    REQUIRE(camera.gameObject().setPersistent(true).ok());
    REQUIRE(scene.world->loadSceneText(R"({"format": "mutt.scene", "version": 2, "objects": []})", "").ok());
    CHECK(near(frame(), {0, 8}));
}

TEST_CASE("a camera stands still while the game is paused") {
    Scene scene;
    GameObject& target = scene.object("Target");
    Camera& camera = scene.camera();
    camera.setFollow(target.handle());
    camera.setSmoothTime(1);
    scene.frame();
    target.transform().setPosition({10, 0});
    corgi::FrameTime paused;
    paused.paused = true;
    paused.unscaledDelta = 0.1f;
    scene.world->runPhase(Phase::Camera, paused);
    CHECK(near(camera.transform().worldPosition(), {0, 0}));
}

TEST_CASE("the first picture of a new scene already shows what the camera follows") {
    Scene scene;
    scene.frame();
    REQUIRE(scene.world->loadSceneText(R"({"format": "mutt.scene", "version": 2, "objects": [
        {"id": "0000000000000001", "name": "Target", "transform": {"position": [40, 3]}},
        {"id": "0000000000000002", "name": "Eye", "components": [{"type": "Camera", "id": "0000000000000003",
         "properties": {"follow": {"$object": "0000000000000001"}}}]}]})", "").ok());

    // The rest of the frame in which the scene was changed.
    scene.world->runPhase(Phase::Structure, {});
    scene.world->runPhase(Phase::Render, {});

    CHECK(near(scene.service().lastView().position, {40, 3}));
}

TEST_CASE("a camera on an object that turns in fixed steps turns as smoothly as the object") {
    Scene scene;
    GameObject& ship = scene.object("Ship");
    ship.transform().setFixedStepMover(true);
    Camera& camera = scene.camera();
    REQUIRE(camera.gameObject().setParent(&ship).ok());
    ship.transform().recordFixedPose();
    ship.transform().setRotation(10);
    ship.transform().recordFixedPose();

    for (const float alpha : {0.0f, 0.5f, 1.0f}) {
        scene.frame(alpha);
        CHECK(scene.service().lastView().rotation == Approx(10 * alpha).margin(1e-3));
    }
}
