#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "mutt/basenji/assert.h"
#include "mutt/beagle/log.h"
#include "mutt/boxer/collider.h"
#include "mutt/boxer/rigidbody.h"
#include "mutt/corgi/game_object.h"
#include "mutt/dalmatian/gpu_device.h"
#include "mutt/dalmatian/rendering_service.h"
#include "mutt/engine/engine.h"
#include "mutt/engine/window_settings.h"
#include "mutt/husky/script.h"

// Measures frames in a real window. Run it by hand in a release build. See docs/specs/terrier.md §4.
//
// usage: mutt_bench [sprites_10k | gameplay_1k] [--seconds <n>]

using namespace mutt;

namespace {

constexpr double limitMs = 8.3;

template <class T>
T orStop(Result<T> result) {
    if (!result) {
        std::fprintf(stderr, "%s\n", result.error().text().c_str());
        std::exit(1);
    }
    if constexpr (!std::is_void_v<T>) {
        return std::move(result).value();
    }
}

// Bodies that nearly stand still would fall asleep, and then cost nothing.
class StayAwake final : public corgi::Component {
protected:
    corgi::Callbacks callbacks() const override { return corgi::Callbacks::FixedUpdate; }
    void OnFixedUpdate(float) override {
        auto* body = gameObject().getComponent<boxer::Rigidbody>();
        if (body && length(body->velocity()) < 0.5f) {
            const Vec2 position = transform().worldPosition();
            body->applyImpulse(position.x > 0 ? Vec2{-2, 6} : Vec2{2, 6}, std::nullopt);
        }
    }
};
struct BenchModule final : corgi::Module {
    std::string_view name() const override { return "bench"; }
    void registerTypes(collie::TypeRegistry& registry) override {
        registry.component<StayAwake>("StayAwake").description("Pushes slow bodies.");
    }
};

corgi::GameObject& create(corgi::World& world, Vec2 position) {
    corgi::GameObject* object = world.scene().createObject("Object");
    object->transform().setPosition(position);
    return *object;
}

void addSprite(corgi::GameObject& object, const labrador::AssetRef<dalmatian::Texture>& texture) {
    auto* sprite = object.addComponent<dalmatian::SpriteRenderer>();
    sprite->setSprite(texture);
    sprite->setRegion(Rect{0, 0, 32, 32});
}

// All of them are in view: the camera shows 71 by 40 units.
void createSprites(corgi::World& world, labrador::AssetManager& assets) {
    const auto texture = assets.load<dalmatian::Texture>("res://coin.png");
    for (int i = 0; i < 10'000; ++i) {
        addSprite(create(world, {static_cast<float>(i % 125) * 0.55f - 34.0f, static_cast<float>(i / 125) * 0.48f - 19.0f}),
                  texture);
    }
}

void createGameplay(corgi::World& world, labrador::AssetManager& assets) {
    const auto texture = assets.load<dalmatian::Texture>("res://coin.png");
    const auto script = assets.load<husky::ScriptAsset>("res://walker.lua");
    const auto wall = [&](Vec2 position, Vec2 size) {
        create(world, position).addComponent<boxer::BoxCollider>()->setSize(size);
    };
    wall({0, -20}, {72, 1});
    wall({0, 20}, {72, 1});
    wall({-35, 0}, {1, 40});
    wall({35, 0}, {1, 40});
    for (int i = 0; i < 1'000; ++i) {
        auto& object = create(world, {static_cast<float>(i % 50) * 1.3f - 32.0f, static_cast<float>(i / 50) * 1.3f - 18.0f});
        addSprite(object, texture);
        object.addComponent<boxer::Rigidbody>();
        if (i % 2 == 0) {
            object.addComponent<boxer::CircleCollider>()->setRadius(0.35f);
            orStop(object.addComponent<husky::Script>()->setScript(script));
        } else {
            object.addComponent<boxer::BoxCollider>()->setSize({0.6f, 0.6f});
        }
        object.addComponent<StayAwake>();
    }
}

struct Scene {
    const char* name;
    void (*create)(corgi::World&, labrador::AssetManager&);
};
constexpr Scene scenes[] = {{"sprites_10k", createSprites}, {"gameplay_1k", createGameplay}};

// Returns whether the scene stayed within its limit.
bool measure(newfoundland::Platform& platform, dalmatian::GpuDevice& gpu, const Project& project, const Scene& scene,
             double seconds) {
    using Clock = std::chrono::steady_clock;
    EngineOptions options;
    options.project = project;
    options.userFolder = project.folder;
    options.gpu = &gpu;
    options.modules.push_back(std::make_unique<BenchModule>());
    const auto engine = orStop(Engine::create(platform, std::move(options)));
    auto world = engine->createWorld();
    orStop(world->loadScene(project.startScene));
    scene.create(*world, engine->assets());

    std::vector<double> frames;
    frames.reserve(1'000'000);
    const auto start = Clock::now();
    const double warmUp = std::min(5.0, seconds);
    auto last = start;
    double total = 0.0;
    while (total < warmUp + seconds) {
        const auto now = Clock::now();
        const double elapsed = std::chrono::duration<double>(now - last).count();
        last = now;
        total = std::chrono::duration<double>(now - start).count();
        if (total > warmUp) {
            frames.push_back(elapsed * 1000.0);
        }
        if (engine->loop().runFrame(*world, elapsed).quit) {
            std::fprintf(stderr, "stopped\n");
            std::exit(1);
        }
    }
    const int drawCalls = static_cast<int>(world->service<dalmatian::RenderingService>()->renderer().statistics().drawCalls);
    world.reset();

    std::ranges::sort(frames);
    const auto at = [&](double part) { return frames[static_cast<std::size_t>(part * static_cast<double>(frames.size() - 1))]; };
    const bool passed = at(0.99) <= limitMs;
    std::printf("%-12s %8zu frames   median %6.3f ms   99th percentile %6.3f ms   maximum %7.3f ms   %d draw calls   %s\n",
                scene.name, frames.size(), at(0.5), at(0.99), frames.back(), drawCalls,
                passed ? "passed" : "TOO SLOW");
    std::fflush(stdout);
    return passed;
}

}  // namespace

int main(int count, char** arguments) {
    basenji::setMainThread();
    const auto log = std::make_shared<beagle::MemorySink>();
    beagle::logger().addSink(log);
    std::string only;
    double seconds = 30.0;
    for (int i = 1; i < count; ++i) {
        if (std::string(arguments[i]) == "--seconds" && i + 1 < count) {
            seconds = std::max(1.0, std::atof(arguments[++i]));
        } else {
            only = arguments[i];
        }
    }

    const auto platform = orStop(newfoundland::createSdlPlatform());
    const Project project = orStop(loadProject(platform->files(), MUTT_BENCH_PROJECT));
    const WindowSettings settings = orStop(readWindowSettings(project));
    const auto window = orStop(platform->createWindow(
        {.title = settings.title, .width = settings.width, .height = settings.height, .resizable = settings.resizable}));
    auto gpu = orStop(dalmatian::createGpuDevice(*platform, window, {.verticalSync = false}));
    if (log->contains("vertical sync cannot be turned off")) {
        std::fprintf(stderr, "vertical sync cannot be turned off, so there is nothing to measure\n");
        return 1;
    }
    std::printf("%s, %s build, commit %s\n", gpu->description().c_str(), MUTT_DEV ? "development" : "release", MUTT_COMMIT);

    bool passed = true;
    bool found = false;
    for (const Scene& scene : scenes) {
        if (only.empty() || only == scene.name) {
            found = true;
            passed = measure(*platform, *gpu, project, scene, seconds) && passed;
        }
    }
    gpu.reset();
    for (const auto& message : log->messages()) {
        if (message.severity >= beagle::Severity::Warning) {
            std::fprintf(stderr, "%s\n", beagle::formatMessage(message).c_str());
            passed = false;
        }
    }
    if (!found) {
        std::fprintf(stderr, "there is no benchmark called %s\n", only.c_str());
    }
    return passed && found ? 0 : 1;
}
