#pragma once

#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstring>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "mutt/beagle/log.h"
#include "mutt/corgi/corgi_module.h"
#include "mutt/corgi/game_object.h"
#include "mutt/dalmatian/camera.h"
#include "mutt/dalmatian/dalmatian_module.h"
#include "mutt/dalmatian/sort_group.h"
#include "mutt/dalmatian/screen_service.h"

namespace mutt::dalmatian::test {

using Catch::Approx;
using corgi::GameObject;
using corgi::Phase;

inline Image solid(int width, int height, Color color) {
    Image image{{width, height}, {}};
    const std::uint32_t packed = color.toRgba8();
    image.pixels.resize(static_cast<std::size_t>(width * height) * 4);
    for (std::size_t i = 0; i < image.pixels.size(); i += 4) {
        std::memcpy(&image.pixels[i], &packed, 4);
    }
    return image;
}
inline void setPixel(Image& image, int x, int y, Color color) {
    const std::uint32_t packed = color.toRgba8();
    std::memcpy(&image.pixels[static_cast<std::size_t>(y * image.size.width + x) * 4], &packed, 4);
}

// A world with rendering, on any device.
template <class Device>
struct Rendering {
    newfoundland::FileSystem files;
    std::filesystem::path root = std::filesystem::temp_directory_path() / ("mutt-render-" + Id64::random().toString());
    std::shared_ptr<beagle::MemorySink> log = std::make_shared<beagle::MemorySink>();
    std::unique_ptr<Device> gpu;
    collie::TypeRegistry registry;
    std::unique_ptr<DalmatianModule> module;
    std::unique_ptr<labrador::AssetManager> assets;
    std::unique_ptr<corgi::World> world;

    explicit Rendering(std::unique_ptr<Device> device,
                       const std::string& section = R"({"layers": ["back", "default", "front"]})")
        : gpu(std::move(device)) {
        basenji::setMainThread();
        beagle::logger().addSink(log);
        std::filesystem::create_directories(root / "user");
        module = std::make_unique<DalmatianModule>(*gpu);
        corgi::CorgiModule core;
        core.registerTypes(registry);
        module->registerTypes(registry);
        REQUIRE(registry.finish().ok());
        assets = std::make_unique<labrador::AssetManager>(
            files, labrador::AssetFolders{root.generic_string(), (root / "user").generic_string()});
        core.registerLoaders(*assets);
        module->registerLoaders(*assets);
        REQUIRE(module->configure(*collie::parse(section)).ok());
        world = std::make_unique<corgi::World>(registry, *assets);
        module->addSystems(*world);
    }
    ~Rendering() {
        world.reset();
        module->shutdown();
        assets.reset();
        beagle::logger().removeSink(log.get());
        std::error_code ignored;
        std::filesystem::remove_all(root, ignored);
    }

    // Writes an image into the project and loads it.
    labrador::AssetRef<Texture> texture(const std::string& name, const Image& image, const std::string& meta = {}) {
        const auto bytes = encodePng(image);
        REQUIRE(bytes.ok());
        const std::string path = (root / name).generic_string();
        REQUIRE(files.writeAtomic(path, std::string_view(reinterpret_cast<const char*>(bytes->data()), bytes->size()))
                    .ok());
        if (!meta.empty()) {
            REQUIRE(files.writeAtomic(path + ".meta", meta).ok());
        }
        REQUIRE(assets->openIndex(labrador::IndexSource::Scan).ok());
        return assets->template load<Texture>("res://" + name);
    }
    GameObject& object(const std::string& name, Vec2 position = {}, GameObject* parent = nullptr) {
        GameObject* object = world->scene().createObject(name, parent);
        object->transform().setPosition(position);
        return *object;
    }
    SpriteRenderer& sprite(const labrador::AssetRef<Texture>& image, Vec2 position, GameObject* parent = nullptr) {
        auto* sprite = object("Sprite", position, parent).template addComponent<SpriteRenderer>();
        sprite->setSprite(image);
        return *sprite;
    }
    Camera& camera(Vec2 position = {}) { return *object("Camera", position).template addComponent<Camera>(); }
    RenderingService& service() { return *world->template service<RenderingService>(); }

    void frame(float alpha = 1.0f) {
        corgi::FrameTime time;
        time.alpha = alpha;
        for (const Phase phase : {Phase::Input, Phase::Start, Phase::Structure, Phase::Camera, Phase::Render}) {
            world->runPhase(phase, time);
        }
    }
};

}  // namespace mutt::dalmatian::test
