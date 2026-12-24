#pragma once

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <chrono>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "mutt/beagle/log.h"
#include "mutt/boxer/boxer_module.h"
#include "mutt/boxer/character_controller.h"
#include "mutt/boxer/rigidbody.h"
#include "mutt/corgi/corgi_module.h"
#include "mutt/corgi/game_object.h"
#include "mutt/dachshund/dachshund_module.h"
#include "mutt/dachshund/tilemap.h"
#include "mutt/dalmatian/camera.h"
#include "mutt/dalmatian/dalmatian_module.h"
#include "mutt/dalmatian/image.h"

namespace mutt::dachshund::test {

using Catch::Approx;
using Catch::Matchers::ContainsSubstring;
using corgi::GameObject;
using corgi::Phase;

// Eight tiles of 16 pixels in two rows. 1 and 3 are solid, 2 is a slope up to the right, and the rest are not solid.
inline const std::string plainTileset = R"({"format": "mutt.tileset", "version": 1,
  "texture": {"path": "res://tiles.png"}, "tileSize": [16, 16],
  "tiles": {"1": {"collision": "full"}, "2": {"collision": [[0, 0], [16, 0], [16, 16]]},
            "3": {"collision": "full"}, "4": {"collision": "none"}}})";

// Tiles 0 to 7 are those of plain.tileset, and 100 to 107 are those of other.tileset. In between, there is nothing.
inline const std::string combinedTileset = R"({"format": "mutt.tileset", "version": 2, "tilesets": [
  {"first": 100, "tileset": {"path": "res://other.tileset"}}, {"first": 0, "tileset": {"path": "res://plain.tileset"}}]})";
// Tile 1 is solid, and tile 5 has a property. The image is too large to share a texture.
inline const std::string otherTileset = R"({"format": "mutt.tileset", "version": 1,
  "texture": {"path": "res://large.png"}, "tileSize": [16, 16],
  "tiles": {"1": {"collision": "full"}, "5": {"properties": {"kind": "door"}}}})";

struct Tiles {
    newfoundland::FileSystem files;
    std::filesystem::path root = std::filesystem::temp_directory_path() / ("mutt-tiles-" + Id64::random().toString());
    std::shared_ptr<beagle::MemorySink> log = std::make_shared<beagle::MemorySink>();
    dalmatian::NullGpuDevice gpu;
    collie::TypeRegistry registry;
    corgi::CorgiModule core;
    dalmatian::DalmatianModule rendering{gpu};
    boxer::BoxerModule physics;
    DachshundModule module;
    std::unique_ptr<labrador::AssetManager> assets;
    std::unique_ptr<corgi::World> world;

    // Other modules come after these. Without a job system, jobs run in jobs().poll().
    explicit Tiles(const std::vector<corgi::Module*>& others = {}, JobSystem* jobs = nullptr) {
        basenji::setMainThread();
        beagle::logger().addSink(log);
        std::filesystem::create_directories(root / "user");
        std::vector<corgi::Module*> modules{&core, &rendering, &physics, &module};
        modules.insert(modules.end(), others.begin(), others.end());
        for (corgi::Module* item : modules) {
            item->registerTypes(registry);
        }
        const auto finished = registry.finish();
        INFO((finished ? "" : finished.error().text()));
        REQUIRE(finished.ok());
        // 16 pixels per unit, so a tile covers one unit.
        REQUIRE(rendering.configure(*collie::parse(R"({"pixelsPerUnit": 16, "layers": ["default", "front"]})")).ok());
        REQUIRE(physics.configure(*collie::parse(R"({"gravity": [0, -10]})")).ok());
        assets = std::make_unique<labrador::AssetManager>(
            files, labrador::AssetFolders{root.generic_string(), (root / "user").generic_string()}, jobs);
        for (corgi::Module* item : modules) {
            item->registerLoaders(*assets);
        }
        writeImage("tiles.png", 64, 32);
        write("plain.tileset", plainTileset);
        world = std::make_unique<corgi::World>(registry, *assets, corgi::WorldMode::Play);
        for (corgi::Module* item : modules) {
            item->addSystems(*world);
        }
    }
    ~Tiles() {
        world.reset();
        assets->collect();
        assets.reset();
        rendering.shutdown();
        beagle::logger().removeSink(log.get());
        std::error_code ignored;
        std::filesystem::remove_all(root, ignored);
    }

    void write(const std::string& name, std::string_view text) {
        REQUIRE(files.writeAtomic((root / name).generic_string(), text).ok());
        // Changed files are found by their size and time, and two writes can be faster than the clock of the file system.
        writes_ += std::chrono::seconds(1);
        std::filesystem::last_write_time(root / name, std::filesystem::last_write_time(root / name) + writes_);
        REQUIRE(assets->openIndex(labrador::IndexSource::Scan).ok());
    }
    void writeImage(const std::string& name, int width, int height) {
        const dalmatian::Image image{{width, height},
                                     std::vector<std::byte>(static_cast<std::size_t>(width * height) * 4, std::byte{255})};
        const auto bytes = dalmatian::encodePng(image);
        REQUIRE(bytes.ok());
        write(name, {reinterpret_cast<const char*>(bytes->data()), bytes->size()});
    }
    labrador::AssetRef<Tileset> tileset(const std::string& name = "plain.tileset") {
        return assets->load<Tileset>("res://" + name);
    }
    // Prepares the combined tileset.
    labrador::AssetRef<Tileset> combined() {
        writeImage("large.png", 1024, 16);
        write("other.tileset", otherTileset);
        write("all.tileset", combinedTileset);
        return tileset("all.tileset");
    }
    Tilemap& map(Vec2 position = {}) {
        GameObject* object = world->scene().createObject("Map");
        object->transform().setPosition(position);
        auto* map = object->addComponent<Tilemap>();
        map->setTileset(tileset());
        return *map;
    }

    // The top left of what a sprite shows, in pixels of the image, which is a part of a shared texture.
    static Vec2 pixelOf(const Tilemap& map, const dalmatian::SpriteInstance& sprite) {
        const dalmatian::TexturePlace& place = map.tileset()->texture()->place();
        return Vec2{sprite.left * static_cast<float>(place.textureSize.width),
                    sprite.top * static_cast<float>(place.textureSize.height)} -
               Vec2{static_cast<float>(place.x), static_cast<float>(place.y)};
    }

    void run(Phase phase) {
        corgi::FrameTime time;
        time.fixedDelta = 1.0f / 60.0f;
        time.alpha = 1.0f;
        world->runPhase(phase, time);
    }
    void step(int count = 1) {
        run(Phase::Structure);
        run(Phase::Start);
        for (int i = 0; i < count; ++i) {
            run(Phase::FixedUpdate);
            run(Phase::Physics);
            run(Phase::PhysicsEvents);
        }
    }
    const dalmatian::Renderer2D& renderer() const {
        return world->service<dalmatian::RenderingService>()->renderer();
    }
    void frame() {
        for (const Phase phase : {Phase::Start, Phase::Structure, Phase::Camera, Phase::Render}) {
            run(phase);
        }
    }

private:
    std::chrono::seconds writes_{0};
};

// Puts tile 1 where the picture has a #. The last row is y = 0.
inline void paint(Tilemap& map, const std::vector<std::string>& rows, int tile = 1) {
    for (std::size_t row = 0; row < rows.size(); ++row) {
        for (std::size_t x = 0; x < rows[row].size(); ++x) {
            if (rows[row][x] == '#') {
                REQUIRE(map.setTile(static_cast<int>(x), static_cast<int>(rows.size() - 1 - row), tile).ok());
            }
        }
    }
}

}  // namespace mutt::dachshund::test
