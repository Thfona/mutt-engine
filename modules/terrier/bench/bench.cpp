#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <random>
#include <string>
#include <vector>

#include "allocations.h"
#include "mutt/basenji/assert.h"
#include "mutt/beagle/log.h"
#include "mutt/bloodhound/nav_grid.h"
#include "mutt/boxer/collider.h"
#include "mutt/boxer/rigidbody.h"
#include "mutt/corgi/game_object.h"
#include "mutt/dachshund/tilemap.h"
#include "mutt/dalmatian/camera.h"
#include "mutt/dalmatian/gpu_device.h"
#include "mutt/dalmatian/image.h"
#include "mutt/dalmatian/lights.h"
#include "mutt/dalmatian/particle_emitter.h"
#include "mutt/dalmatian/rendering_service.h"
#include "mutt/engine/engine.h"
#include "mutt/engine/window_settings.h"
#include "mutt/greyhound/frame_limiter.h"
#include "mutt/greyhound/window_service.h"
#include "mutt/husky/script.h"

// Measures frames in a real window. Run it by hand in a release build. See docs/specs/terrier.md §4.
//
// usage: mutt_bench [sprites_10k | gameplay_1k | tilemap_1m | particles_10k | lights_100 | paths_100 | background_load |
//                    frame_rate] [--seconds <n>] [--low-end] [--project <folder>]
//
// With --low-end, it runs the scenes that also have a limit on the low-end machine, and uses that limit. The project is
// only needed if the program was moved to another computer.

using namespace mutt;

namespace {

constexpr double referenceLimitMs = 8.3;
constexpr double lowEndLimitMs = 16.6;
// What the program was started with.
double limitMs = referenceLimitMs;
std::string projectFolder = MUTT_BENCH_PROJECT;
// A few frames may allocate memory, because buffers grow and new parts of a map come into view. Work that allocates in
// each fixed step would do so in 60 frames per second.
constexpr double allocatingFramesPerSecond = 6.0;
// Frames in which a benchmark changes its scene do not count. For example, Box2D allocates memory for every new shape.
bool sceneChanged = false;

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
// Flies over a tilemap in a large circle, and changes one tile in each fixed step.
class Flight final : public corgi::Component {
public:
    void follow(dachshund::Tilemap& map) { map_ = &map; }

protected:
    corgi::Callbacks callbacks() const override { return corgi::Callbacks::Update | corgi::Callbacks::FixedUpdate; }
    void OnUpdate(float delta) override {
        angle_ += delta * 0.2f;
        transform().setPosition({500.0f + 400.0f * std::cos(angle_), 500.0f + 400.0f * std::sin(angle_)});
    }
    void OnFixedUpdate(float) override {
        const auto [x, y] = map_->worldToCell(transform().worldPosition());
        orStop(map_->setTile(x, y, map_->getTile(x, y) == 1 ? -1 : 1));
        sceneChanged = true;
    }

private:
    dachshund::Tilemap* map_ = nullptr;
    float angle_ = 0.0f;
};
struct BenchModule final : corgi::Module {
    std::string_view name() const override { return "bench"; }
    void registerTypes(collie::TypeRegistry& registry) override {
        registry.component<StayAwake>("StayAwake").description("Pushes slow bodies.");
        registry.component<Flight>("Flight").description("Moves the camera.");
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

// As many as one emitter can have, with everything that a particle can do.
void createParticles(corgi::World& world, labrador::AssetManager& assets) {
    using Clock = std::chrono::steady_clock;
    auto& emitter = *create(world, {0, -10}).addComponent<dalmatian::ParticleEmitter>();
    emitter.setSprite(assets.load<dalmatian::Texture>("res://coin.png"));
    emitter.setMaxParticles(dalmatian::ParticleEmitter::mostParticles);
    emitter.setRate(8'000);
    emitter.setLifetime({1.5f, 2.5f});
    emitter.setSpeed({5, 20});
    emitter.setSpread(90);
    emitter.setRotation({0, 360});
    emitter.setSpin({-180, 180});
    emitter.setGravity({0, -9});
    emitter.setDrag(0.3f);
    emitter.setSizeOverLife({1, 0.2f});
    orStop(emitter.setColors({Color::white(), {1, 0.5f, 0, 1}, {0.5f, 0, 0, 0}}));
    emitter.play();
    std::vector<dalmatian::SpriteInstance> sprites;
    double total = 0.0;
    constexpr int warmUp = 600;
    constexpr int frames = 600;
    for (int i = 0; i < warmUp + frames; ++i) {
        const auto start = Clock::now();
        emitter.advance(1.0f / 144.0f, 1.0f);
        sprites.clear();
        static_cast<void>(emitter.draw(emitter.sprite().get(), emitter.transform().renderMatrix(1.0f), sprites));
        if (i >= warmUp) {
            total += std::chrono::duration<double, std::milli>(Clock::now() - start).count();
        }
    }
    constexpr double particleLimitMs = 1.0;
    const double average = total / frames;
    std::printf("%-15s moving %zu particles takes %.3f ms\n", "particles_10k", sprites.size(), average);
    if (average > particleLimitMs) {
        std::fprintf(stderr, "moving the particles is TOO SLOW\n");
        std::exit(1);
    }
}

// All of them are in view, and overlap.
void createLights(corgi::World& world, labrador::AssetManager& assets) {
    createSprites(world, assets);
    create(world, {0, 0}).addComponent<dalmatian::AmbientLight>()->setIntensity(0.2f);
    for (int i = 0; i < 100; ++i) {
        auto& light = *create(world, {static_cast<float>(i % 10) * 7.0f - 31.5f, static_cast<float>(i / 10) * 4.0f - 18.0f})
                           .addComponent<dalmatian::PointLight>();
        light.setRadius(8);
        light.setIntensity(0.5f);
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

// Caves in 1,000 by 1,000 tiles, with slopes and platforms.
void createTilemap(corgi::World& world, labrador::AssetManager& assets) {
    using Clock = std::chrono::steady_clock;
    constexpr int side = 1'000;
    auto& map = *create(world, {0, 0}).addComponent<dachshund::Tilemap>();
    map.setTileset(assets.load<dachshund::Tileset>("res://tiles.tileset"));
    orStop(map.setCellSize(Vec2{1, 1}));
    std::vector<dachshund::CellTile> tiles;
    tiles.reserve(std::size_t{side} * side);
    std::mt19937 random(1);
    for (int y = 0; y < side; ++y) {
        for (int x = 0; x < side; ++x) {
            const float height = std::sin(static_cast<float>(x) * 0.13f) * 3.0f + std::sin(static_cast<float>(x) * 0.031f) * 5.0f;
            const bool cave = std::fmod(static_cast<float>(y) + height + 100.0f, 20.0f) > 12.0f;
            const unsigned chance = random() % 100;
            const int tile = cave ? (chance < 2 ? 3 : -1) : (chance < 4 ? 2 : 1);
            tiles.push_back({{x, y}, tile});
        }
    }
    orStop(map.setTiles(tiles));
    const auto milliseconds = [](auto&& function) {
        const auto start = Clock::now();
        function();
        return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
    };
    std::size_t groups = 0;
    const double first = milliseconds([&] { groups = map.shapeGroups().size(); });
    double slowest = 0.0;
    for (int i = 0; i < 100; ++i) {
        slowest = std::max(slowest, milliseconds([&] {
            orStop(map.setTile(400 + i, 400, i % 2 == 0 ? 1 : -1));
            static_cast<void>(map.shapeGroups());
        }));
    }
    std::printf("%-15s outlines of %zu chunks in %.1f ms, after changing one tile in at most %.3f ms\n", "tilemap_1m", groups,
                first, slowest);
    corgi::GameObject* camera = world.scene().find("Camera");
    MUTT_ASSERT(camera);
    camera->addComponent<Flight>()->follow(map);
}

// Has a scene with 200 MB of images, as they are in memory. The files are too large for the repository.
class LargeProject {
public:
    explicit LargeProject(const newfoundland::FileSystem& files)
        : folder_(std::filesystem::temp_directory_path() / ("mutt-bench-" + Id64::random().toString())) {
        std::filesystem::create_directories(folder_);
        const auto write = [&](const std::string& name, std::string_view text) {
            orStop(files.writeAtomic((folder_ / name).generic_string(), text));
        };
        std::filesystem::copy(projectFolder, folder_, std::filesystem::copy_options::overwrite_existing);
        std::string objects;
        for (int i = 0; i < imageCount; ++i) {
            const std::string name = std::to_string(i);
            const auto png = orStop(dalmatian::encodePng(makeImage(static_cast<unsigned>(i))));
            write(name + ".png", {reinterpret_cast<const char*>(png.data()), png.size()});
            objects += R"(,{"id": "00000000000001)" + std::to_string(10 + i) + R"(", "components": [{"id": "00000000000002)" +
                       std::to_string(10 + i) + R"(", "type": "SpriteRenderer", "properties": {"sprite": {"path": "res://)" +
                       name + R"(.png"}}}]})";
        }
        write("large.scene", R"({"format": "mutt.scene", "version": 1, "objects": [{"id": "0000000000000001",
            "components": [{"id": "0000000000000002", "type": "Camera"}]})" + objects + "]}");
    }
    ~LargeProject() {
        std::error_code ignored;
        std::filesystem::remove_all(folder_, ignored);
    }
    LargeProject(const LargeProject&) = delete;
    LargeProject& operator=(const LargeProject&) = delete;

    std::string folder() const { return folder_.generic_string(); }

private:
    static constexpr int imageCount = 12;

    // Noise in blocks, which compresses about as well as drawings do.
    static dalmatian::Image makeImage(unsigned seed) {
        constexpr int side = 2048;
        dalmatian::Image image{{side, side}, std::vector<std::byte>(std::size_t{side} * side * 4)};
        std::mt19937 random(seed);
        std::vector<std::uint32_t> colors(side / 8);
        for (std::size_t y = 0; y < side; ++y) {
            if (y % 8 == 0) {
                std::ranges::generate(colors, random);
            }
            for (std::size_t x = 0; x < side; ++x) {
                for (std::size_t channel = 0; channel < 4; ++channel) {
                    image.pixels[(y * side + x) * 4 + channel] =
                        channel == 3 ? std::byte{255} : static_cast<std::byte>(colors[x / 8] >> (channel * 8));
                }
            }
        }
        return image;
    }

    std::filesystem::path folder_;
};

struct Scene {
    const char* name;
    void (*create)(corgi::World&, labrador::AssetManager&);
    bool hasLowEndLimit = false;
};
constexpr Scene scenes[] = {{"sprites_10k", createSprites, true}, {"gameplay_1k", createGameplay, true},
                            {"tilemap_1m", createTilemap, true}, {"particles_10k", createParticles}, {"lights_100", createLights}};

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
    std::uint64_t allocations = 0;
    std::size_t allocatingFrames = 0;
    while (total < warmUp + seconds) {
        const auto now = Clock::now();
        const double elapsed = std::chrono::duration<double>(now - last).count();
        last = now;
        total = std::chrono::duration<double>(now - start).count();
        const bool measured = total > warmUp;
        if (measured) {
            frames.push_back(elapsed * 1000.0);
        }
        const std::uint64_t before = bench::allocationCount();
        sceneChanged = false;
        if (engine->loop().runFrame(*world, elapsed).quit) {
            std::fprintf(stderr, "stopped\n");
            std::exit(1);
        }
        if (const std::uint64_t made = bench::allocationCount() - before; measured && !sceneChanged && made > 0) {
            allocations += made;
            ++allocatingFrames;
        }
    }
    const int drawCalls = static_cast<int>(world->service<dalmatian::RenderingService>()->renderer().statistics().drawCalls);
    world.reset();

    std::ranges::sort(frames);
    const auto at = [&](double part) { return frames[static_cast<std::size_t>(part * static_cast<double>(frames.size() - 1))]; };
    const bool allocates = static_cast<double>(allocatingFrames) > allocatingFramesPerSecond * seconds;
    const bool passed = at(0.99) <= limitMs && !allocates;
    std::printf("%-15s %8zu frames   median %6.3f ms   99th percentile %6.3f ms   maximum %7.3f ms   %d draw calls   %llu allocations in %zu frames   %s\n",
                scene.name, frames.size(), at(0.5), at(0.99), frames.back(), drawCalls,
                static_cast<unsigned long long>(allocations), allocatingFrames,
                passed ? "passed" : allocates ? "ALLOCATES" : "TOO SLOW");
    std::fflush(stdout);
    return passed;
}

// Every frame counts, from the start of the load to the first frames of the new scene.
bool measureLoading(newfoundland::Platform& platform, dalmatian::GpuDevice& gpu) {
    using Clock = std::chrono::steady_clock;
    constexpr double loadingLimitMs = 33.0;
    const LargeProject files(platform.files());
    const Project project = orStop(loadProject(platform.files(), files.folder()));
    EngineOptions options;
    options.project = project;
    options.userFolder = project.folder;
    options.gpu = &gpu;
    options.indexSource = labrador::IndexSource::Scan;
    options.modules.push_back(std::make_unique<BenchModule>());
    const auto engine = orStop(Engine::create(platform, std::move(options)));
    auto world = engine->createWorld();
    orStop(world->loadScene(project.startScene));
    createSprites(*world, engine->assets());

    std::vector<double> frames;
    auto last = Clock::now();
    const auto run = [&](int count) {
        for (int i = 0; i < count; ++i) {
            const auto now = Clock::now();
            const double elapsed = std::chrono::duration<double>(now - last).count();
            last = now;
            frames.push_back(elapsed * 1000.0);
            if (engine->loop().runFrame(*world, elapsed).quit) {
                std::fprintf(stderr, "stopped\n");
                std::exit(1);
            }
        }
    };
    run(500);
    frames.clear();
    const auto start = Clock::now();
    const auto load = world->loadSceneAsync("res://large.scene");
    while (world->scene().path() != "res://large.scene" && !load->error()) {
        run(1);
    }
    const double seconds = std::chrono::duration<double>(Clock::now() - start).count();
    run(10);
    if (load->error()) {
        std::fprintf(stderr, "%s\n", load->error()->c_str());
        return false;
    }
    world.reset();
    const double longest = *std::ranges::max_element(frames);
    const bool passed = longest <= loadingLimitMs;
    std::printf("%-15s %8zu frames   loaded in %.2f s   maximum %7.3f ms   %s\n", "background_load", frames.size(), seconds,
                longest, passed ? "passed" : "TOO SLOW");
    return passed;
}

// 100 searches begin in one frame, on a map of 256 by 256 tiles. No frame may wait for them.
bool measurePaths(newfoundland::Platform& platform, dalmatian::GpuDevice& gpu, const Project& project, double seconds) {
    using Clock = std::chrono::steady_clock;
    constexpr double pathLimitMs = 33.0;
    constexpr int side = 256;
    constexpr int searches = 100;
    struct Answer final : collie::Callback {
        mutable int count = 0;
        mutable int found = 0;
        void call(collie::ComponentRef, const collie::VarList& arguments) const override {
            ++count;
            found += arguments[0].isNull() ? 0 : 1;
        }
    };
    EngineOptions options;
    options.project = project;
    options.userFolder = project.folder;
    options.gpu = &gpu;
    options.modules.push_back(std::make_unique<BenchModule>());
    const auto engine = orStop(Engine::create(platform, std::move(options)));
    auto world = engine->createWorld();
    orStop(world->loadScene(project.startScene));
    auto& object = create(*world, {0, 0});
    auto& map = *object.addComponent<dachshund::Tilemap>();
    map.setTileset(engine->assets().load<dachshund::Tileset>("res://tiles.tileset"));
    orStop(map.setCellSize(Vec2{1, 1}));
    std::mt19937 random(1);
    const auto place = [&] { return static_cast<int>(random() % side); };
    std::vector<dachshund::CellTile> tiles;
    for (int i = 0; i < side * side; ++i) {
        tiles.push_back({{i % side, i / side}, 0});
    }
    // Walls that make the paths long.
    for (int i = 0; i < 250; ++i) {
        const int x = place();
        const int y = place();
        for (int step = 0; step < 24; ++step) {
            tiles.push_back({i % 2 == 0 ? dachshund::Cell{std::min(side - 1, x + step), y}
                                        : dachshund::Cell{x, std::min(side - 1, y + step)}, 1});
        }
    }
    orStop(map.setTiles(tiles));
    auto& grid = *object.addComponent<bloodhound::NavGrid>();

    std::vector<double> frames;
    std::vector<double> waits;
    int found = 0;
    auto last = Clock::now();
    const auto run = [&] {
        const auto now = Clock::now();
        const double elapsed = std::chrono::duration<double>(now - last).count();
        last = now;
        frames.push_back(elapsed * 1000.0);
        if (engine->loop().runFrame(*world, elapsed).quit) {
            std::fprintf(stderr, "stopped\n");
            std::exit(1);
        }
    };
    for (int i = 0; i < 500; ++i) {
        run();
    }
    frames.clear();
    const auto start = Clock::now();
    while (std::chrono::duration<double>(Clock::now() - start).count() < seconds) {
        const auto answer = std::make_shared<Answer>();
        const auto began = Clock::now();
        // A new tile, so that the searches need a new copy of the grid.
        orStop(map.setTile(place(), place(), static_cast<int>(waits.size() % 2)));
        for (int i = 0; i < searches; ++i) {
            const auto point = [&] { return Vec2{static_cast<float>(place()) + 0.5f, static_cast<float>(place()) + 0.5f}; };
            const Vec2 from = point();
            orStop(grid.findPath(from, point(), answer, {}));
        }
        while (answer->count < searches) {
            run();
        }
        waits.push_back(std::chrono::duration<double, std::milli>(Clock::now() - began).count());
        found += answer->found;
        for (int i = 0; i < 20; ++i) {
            run();
        }
    }
    world.reset();
    std::ranges::sort(waits);
    const double longest = *std::ranges::max_element(frames);
    const bool passed = longest <= pathLimitMs;
    std::printf("%-15s %8zu frames   %zu times %d searches, answered after %.1f ms, at most %.1f ms   %.0f%% found   maximum %7.3f ms   %s\n",
                "paths_100", frames.size(), waits.size(), searches, waits[waits.size() / 2], waits.back(),
                100.0 * found / (static_cast<double>(waits.size()) * searches), longest, passed ? "passed" : "TOO SLOW");
    std::fflush(stdout);
    return passed;
}

// Switches vertical sync and the limit while a game runs, and counts its frames. The object must travel as far as the
// time says at every frame rate.
bool measureFrameRate(newfoundland::Platform& platform, dalmatian::GpuDevice& gpu, const Project& project, double seconds) {
    class Traveller final {
    public:
        explicit Traveller(corgi::GameObject& object) : object_(object) {}
        void move(float delta) {
            const Vec2 position = object_.transform().position();
            object_.transform().setPosition({position.x + delta, position.y});
        }
        double distance() const { return object_.transform().position().x; }

    private:
        corgi::GameObject& object_;
    };
    EngineOptions options;
    options.project = project;
    options.userFolder = project.folder;
    options.gpu = &gpu;
    options.modules.push_back(std::make_unique<BenchModule>());
    const auto engine = orStop(Engine::create(platform, std::move(options)));
    auto world = engine->createWorld();
    orStop(world->loadScene(project.startScene));
    createSprites(*world, engine->assets());
    auto& window = *world->service<greyhound::WindowService>();

    struct Setting {
        bool vsync;
        int maxFps;
    };
    constexpr Setting settings[] = {{false, 30}, {false, 60}, {false, 120}, {false, 144}, {false, 240}, {true, 0}, {true, 30}, {false, 0}};
    bool passed = true;
    for (const Setting& setting : settings) {
        window.setVsync(setting.vsync);
        orStop(window.setMaxFps(setting.maxFps));
        Traveller traveller(create(*world, {0, 0}));
        greyhound::FrameLimiter limiter;
        std::vector<double> frames;
        std::uint64_t last = platform.ticksNs();
        const auto run = [&](double duration) {
            const std::uint64_t start = last;
            while (static_cast<double>(last - start) * 1e-9 < duration) {
                limiter.wait(platform, window.maxFps());
                const std::uint64_t now = platform.ticksNs();
                const double elapsed = static_cast<double>(now - last) * 1e-9;
                last = now;
                frames.push_back(elapsed * 1000.0);
                if (engine->loop().runFrame(*world, elapsed).quit) {
                    std::fprintf(stderr, "stopped\n");
                    std::exit(1);
                }
                traveller.move(world->frameTime().delta);
            }
            return static_cast<double>(last - start) * 1e-9;
        };
        run(1.0);
        frames.clear();
        const double before = traveller.distance();
        const double took = run(seconds);
        const double travelled = traveller.distance() - before;
        const double fps = static_cast<double>(frames.size()) / took;
        std::ranges::sort(frames);
        const auto at = [&](double part) { return frames[static_cast<std::size_t>(part * static_cast<double>(frames.size() - 1))]; };
        const bool keepsLimit = setting.maxFps == 0 || (fps <= setting.maxFps * 1.01 && fps >= setting.maxFps * 0.99);
        const bool good = window.vsync() == setting.vsync && keepsLimit && std::abs(travelled / took - 1.0) < 0.01;
        std::printf("frame_rate      vsync %-3s   limit %3d   %7.1f FPS   frames of %6.3f to %6.3f ms (98%%)   moved %.3f units per second   %s\n",
                    window.vsync() ? "on" : "off", window.maxFps(), fps, at(0.01), at(0.99), travelled / took,
                    good ? "passed" : "FAILED");
        std::fflush(stdout);
        passed = passed && good;
    }
    world.reset();
    return passed;
}

}  // namespace

int main(int count, char** arguments) {
    if (!bench::watchAllocations()) {
        std::fprintf(stderr, "allocations cannot be counted\n");
        return 1;
    }
    basenji::setMainThread();
    const auto log = std::make_shared<beagle::MemorySink>();
    beagle::logger().addSink(log);
    std::string only;
    double seconds = 30.0;
    bool isLowEnd = false;
    for (int i = 1; i < count; ++i) {
        if (std::string(arguments[i]) == "--seconds" && i + 1 < count) {
            seconds = std::max(1.0, std::atof(arguments[++i]));
        } else if (std::string(arguments[i]) == "--project" && i + 1 < count) {
            projectFolder = arguments[++i];
        } else if (std::string(arguments[i]) == "--low-end") {
            isLowEnd = true;
            limitMs = lowEndLimitMs;
        } else {
            only = arguments[i];
        }
    }

    const auto platform = orStop(newfoundland::createSdlPlatform());
    const Project project = orStop(loadProject(platform->files(), projectFolder));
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
        if (only.empty() ? !isLowEnd || scene.hasLowEndLimit : only == scene.name) {
            found = true;
            passed = measure(*platform, *gpu, project, scene, seconds) && passed;
        }
    }
    const bool all = only.empty() && !isLowEnd;
    if (all || only == "paths_100") {
        found = true;
        passed = measurePaths(*platform, *gpu, project, seconds) && passed;
    }
    if (all || only == "background_load") {
        found = true;
        passed = measureLoading(*platform, *gpu) && passed;
    }
    if (only == "frame_rate") {
        found = true;
        passed = measureFrameRate(*platform, *gpu, project, std::min(seconds, 6.0)) && passed;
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
