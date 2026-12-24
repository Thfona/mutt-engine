#include <cmath>

#include "mutt/dalmatian/particle_emitter.h"
#include "rendering_fixture.h"

using namespace mutt;
using namespace mutt::dalmatian;
using namespace mutt::dalmatian::test;

namespace {

struct Scene : Rendering<NullGpuDevice> {
    Scene() : Rendering(std::make_unique<NullGpuDevice>()) {}

    ParticleEmitter& emitter(Vec2 position = {}) {
        auto& made = *object("Emitter", position).addComponent<ParticleEmitter>();
        made.setSeed(7);
        return made;
    }
    // One frame, in which this much time passes.
    void pass(float seconds, bool paused = false) {
        corgi::FrameTime time;
        time.delta = paused ? 0.0f : seconds;
        time.unscaledDelta = seconds;
        time.paused = paused;
        world->runPhase(Phase::Structure, time);  // new components take part from now on
        world->runPhase(Phase::Start, time);
        world->runPhase(Phase::Animation, time);
    }
    static std::vector<SpriteInstance> sprites(const ParticleEmitter& emitter) {
        std::vector<SpriteInstance> result;
        emitter.draw(nullptr, emitter.transform().renderMatrix(1), result);
        return result;
    }
};

Vec2 centerOf(const SpriteInstance& sprite) {
    return sprite.position + sprite.xAxis * 0.5f + sprite.yAxis * 0.5f;
}

}  // namespace

TEST_CASE("the same seed gives the same particles at every frame rate") {
    const bool local = GENERATE(false, true);
    CAPTURE(local);
    std::vector<std::vector<SpriteInstance>> results;
    for (const int rate : {30, 60, 144}) {
        Scene scene;
        ParticleEmitter& emitter = scene.emitter({1, 2});
        emitter.setRate(47);
        emitter.setBurst(5);
        emitter.setDuration(0.71f);
        emitter.setMaxParticles(40);
        emitter.setLifetime({0.4f, 1.3f});
        emitter.setSpeed({1, 4});
        emitter.setRotation({-90, 90});
        emitter.setSpin({-200, 200});
        emitter.setGravity({0, -5});
        emitter.setDrag(0.5f);
        emitter.setShape(EmitterShape::Circle);
        emitter.setSizeOverLife({1, 0});
        REQUIRE(emitter.setColors({{1, 0, 0, 1}, {0, 1, 0, 1}, {0, 0, 1, 0}}).ok());
        emitter.setSpace(local ? ParticleSpace::Local : ParticleSpace::World);
        scene.pass(0);
        for (int i = 0; i < rate * 2; ++i) {
            scene.pass(1.0f / static_cast<float>(rate));
        }
        results.push_back(Scene::sprites(emitter));
    }

    REQUIRE(results[0].size() > 20);
    for (std::size_t i = 1; i < results.size(); ++i) {
        REQUIRE(results[i].size() == results[0].size());
        for (std::size_t k = 0; k < results[0].size(); ++k) {
            CHECK(length(results[i][k].position - results[0][k].position) < 1e-3f);
            CHECK(length(results[i][k].xAxis - results[0][k].xAxis) < 1e-3f);
        }
    }
}

TEST_CASE("without a seed, two emitters differ") {
    Scene scene;
    ParticleEmitter& one = scene.emitter();
    ParticleEmitter& two = scene.emitter();
    one.setSeed(0);
    two.setSeed(0);
    scene.pass(0);
    scene.pass(0.25f);
    REQUIRE(Scene::sprites(one).size() == Scene::sprites(two).size());
    CHECK(length(Scene::sprites(one)[0].position - Scene::sprites(two)[0].position) > 1e-4f);
}

TEST_CASE("a particle follows the formula of its path") {
    Scene scene;
    ParticleEmitter& emitter = scene.emitter({1, 1});
    emitter.setRate(0);
    emitter.setBurst(1);
    emitter.setDirection(0);
    emitter.setSpread(0);
    emitter.setSpeed({3, 3});
    emitter.setGravity({0, -2});
    emitter.setLifetime({4, 4});
    emitter.setLoop(false);
    emitter.setSize({1, 1});
    emitter.setSizeOverLife({1, 3});
    REQUIRE(emitter.setColors({{0, 0, 0, 1}, {1, 1, 1, 1}}).ok());
    scene.pass(0);
    scene.pass(2);

    auto sprites = Scene::sprites(emitter);
    REQUIRE(sprites.size() == 1);
    CHECK(centerOf(sprites[0]).x == Approx(7));
    CHECK(centerOf(sprites[0]).y == Approx(-3));
    CHECK(length(sprites[0].xAxis) == Approx(2));
    CHECK(sprites[0].tint == Color{0.5f, 0.5f, 0.5f, 1}.toRgba8());

    // Half of the speed is lost in each second, so the way after 2 seconds is 3 * (1 - 0.25) / ln 2.
    emitter.setDrag(0.5f);
    emitter.setGravity({});
    sprites = Scene::sprites(emitter);
    CHECK(centerOf(sprites[0]).x == Approx(1 + 3 * 0.75f / std::log(2.0f)));
}

TEST_CASE("particles in the world stay behind, and local ones move along") {
    const bool local = GENERATE(false, true);
    CAPTURE(local);
    Scene scene;
    ParticleEmitter& emitter = scene.emitter();
    emitter.setRate(0);
    emitter.setBurst(1);
    emitter.setSpeed({0, 0});
    emitter.setLifetime({9, 9});
    emitter.setDuration(100);
    emitter.setSpace(local ? ParticleSpace::Local : ParticleSpace::World);
    scene.pass(0);
    emitter.transform().setPosition({5, 0});
    emitter.transform().setScale({2, 2});
    scene.pass(0.1f);
    const auto sprites = Scene::sprites(emitter);
    REQUIRE(sprites.size() == 1);
    CHECK(centerOf(sprites[0]).x == Approx(local ? 5 : 0).margin(1e-5));
    CHECK(length(sprites[0].xAxis) == Approx(local ? 0.5f : 0.25f));
}

TEST_CASE("a moving object leaves particles all along its way") {
    Scene scene;
    ParticleEmitter& emitter = scene.emitter();
    emitter.setRate(10);
    emitter.setSpeed({0, 0});
    emitter.setLifetime({9, 9});
    scene.pass(0);
    emitter.transform().setPosition({10, 0});
    scene.pass(0.99f);
    auto sprites = Scene::sprites(emitter);
    REQUIRE(sprites.size() == 10);
    CHECK(centerOf(sprites[5]).x == Approx(5.05f).margin(0.02));

    // But not where it never was.
    emitter.clear();
    emitter.transform().teleport({100, 0});
    scene.pass(0.5f);
    sprites = Scene::sprites(emitter);
    REQUIRE_FALSE(sprites.empty());
    CHECK(centerOf(sprites[0]).x == Approx(100));
}

TEST_CASE("an emitter without loop finishes once") {
    Scene scene;
    ParticleEmitter& emitter = scene.emitter();
    emitter.setLoop(false);
    emitter.setDuration(0.5f);
    emitter.setLifetime({0.3f, 0.3f});
    int finished = 0;
    const auto subscription = emitter.gameObject().events().subscribe<ParticlesFinished>(emitter, [&](const ParticlesFinished& event) {
        CHECK(scene.world->find(event.emitter) == &emitter);
        ++finished;
    });
    for (int i = 0; i < 7; ++i) {
        scene.pass(0.1f);
        CHECK(emitter.isAlive());
    }
    CHECK(finished == 0);
    for (int i = 0; i < 5; ++i) {
        scene.pass(0.1f);
    }
    CHECK_FALSE(emitter.isAlive());
    CHECK(finished == 1);
    emitter.play();
    CHECK(emitter.isAlive());
    for (int i = 0; i < 12; ++i) {
        scene.pass(0.1f);
    }
    CHECK(finished == 2);
}

TEST_CASE("a pause stops particles, unless their object runs while paused") {
    Scene scene;
    ParticleEmitter& still = scene.emitter();
    ParticleEmitter& running = scene.emitter();
    running.gameObject().setRunWhilePaused(true);
    scene.pass(0);
    for (int i = 0; i < 5; ++i) {
        scene.pass(0.11f, true);
    }
    CHECK(still.particleCount() == 1);
    CHECK(running.particleCount() == 6);
}

TEST_CASE("scripts start, stop, add, and remove particles") {
    Scene scene;
    ParticleEmitter& emitter = scene.emitter();
    emitter.setPlayOnStart(false);
    emitter.setMaxParticles(20);
    scene.pass(0.5f);
    CHECK_FALSE(emitter.isAlive());
    emitter.emit(8);
    scene.pass(0.1f);
    CHECK(emitter.particleCount() == 8);
    emitter.emit(100);
    scene.pass(0.1f);
    CHECK(emitter.particleCount() == 20);
    emitter.clear();
    CHECK(emitter.particleCount() == 0);
    emitter.play();
    scene.pass(0);
    scene.pass(0.35f);
    CHECK(emitter.particleCount() == 4);
    emitter.stop();
    scene.pass(0.35f);
    CHECK(emitter.particleCount() == 4);
}

TEST_CASE("another rate applies from now on, and does not catch up") {
    Scene scene;
    ParticleEmitter& emitter = scene.emitter();
    emitter.setRate(1);
    emitter.setLifetime({1000, 1000});
    emitter.setMaxParticles(10'000);
    scene.pass(0);
    for (int i = 0; i < 99; ++i) {
        scene.pass(0.1f);
    }
    CHECK(emitter.particleCount() == 10);
    emitter.setRate(100);
    scene.pass(0.1f);
    CHECK(emitter.particleCount() >= 19);
    CHECK(emitter.particleCount() <= 21);
    emitter.setRate(0);
    const std::size_t count = emitter.particleCount();
    scene.pass(5);
    emitter.setRate(10);
    scene.pass(0.05f);
    CHECK(emitter.particleCount() == count + 1);
}

TEST_CASE("a burst comes once, or once in each round") {
    Scene scene;
    ParticleEmitter& emitter = scene.emitter();
    emitter.setRate(0);
    emitter.setBurst(3);
    emitter.setLifetime({1000, 1000});
    scene.pass(0);
    CHECK(emitter.particleCount() == 3);
    scene.pass(2.5f);
    CHECK(emitter.particleCount() == 9);
    emitter.clear();
    emitter.setLoop(false);
    emitter.play();
    scene.pass(0);
    emitter.setDuration(5);
    scene.pass(2.5f);
    CHECK(emitter.particleCount() == 3);
}

TEST_CASE("all particles of an emitter are one item, which is left out if it is not in view") {
    Scene scene;
    scene.camera();
    ParticleEmitter& emitter = scene.emitter();
    emitter.setBurst(50);
    scene.pass(0);
    scene.frame();
    REQUIRE(scene.gpu->passes().size() == 1);
    REQUIRE(scene.gpu->passes()[0].draws.size() == 1);
    CHECK(scene.gpu->passes()[0].draws[0].count == emitter.particleCount());
    emitter.clear();
    emitter.transform().teleport({1000, 0});
    emitter.play();
    scene.pass(0);
    CHECK(emitter.particleCount() > 0);
    scene.frame();
    CHECK(scene.gpu->passes()[0].draws.empty());
}

TEST_CASE("there are one to eight colours") {
    Scene scene;
    ParticleEmitter& emitter = scene.emitter();
    CHECK_FALSE(emitter.setColors({}).ok());
    CHECK(emitter.setColors(std::vector<Color>(8)).ok());
    CHECK_FALSE(emitter.setColors(std::vector<Color>(9)).ok());
}
