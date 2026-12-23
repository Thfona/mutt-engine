#pragma once

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "mutt/beagle/log.h"
#include "mutt/corgi/corgi_module.h"
#include "mutt/corgi/events.h"
#include "mutt/corgi/game_object.h"
#include "mutt/corgi/transform.h"
#include "mutt/dalmatian/dalmatian_module.h"
#include "mutt/dalmatian/image.h"
#include "mutt/dalmatian/sprite_renderer.h"
#include "mutt/poodle/animator.h"
#include "mutt/poodle/poodle_module.h"

namespace mutt::poodle::test {

using corgi::GameObject;
using corgi::Phase;

struct Animation {
    newfoundland::FileSystem files;
    std::filesystem::path root = std::filesystem::temp_directory_path() / ("mutt-anim-" + Id64::random().toString());
    std::shared_ptr<beagle::MemorySink> log = std::make_shared<beagle::MemorySink>();
    dalmatian::NullGpuDevice gpu;
    collie::TypeRegistry registry;
    corgi::CorgiModule core;
    dalmatian::DalmatianModule rendering{gpu};
    PoodleModule module;
    std::unique_ptr<labrador::AssetManager> assets;
    std::unique_ptr<corgi::World> world;

    Animation() {
        basenji::setMainThread();
        beagle::logger().addSink(log);
        std::filesystem::create_directories(root / "user");
        const std::vector<corgi::Module*> modules{&core, &rendering, &module};
        for (corgi::Module* item : modules) {
            item->registerTypes(registry);
        }
        const auto finished = registry.finish();
        INFO((finished ? std::string() : finished.error().text()));
        REQUIRE(finished.ok());
        REQUIRE(rendering.configure({}).ok());
        assets = std::make_unique<labrador::AssetManager>(
            files, labrador::AssetFolders{root.generic_string(), (root / "user").generic_string()});
        for (corgi::Module* item : modules) {
            item->registerLoaders(*assets);
        }
        const dalmatian::Image image{{64, 16}, std::vector<std::byte>(std::size_t{64} * 16 * 4, std::byte{255})};
        const auto bytes = dalmatian::encodePng(image);
        REQUIRE(bytes.ok());
        write("hero.png", {reinterpret_cast<const char*>(bytes->data()), bytes->size()});
        world = std::make_unique<corgi::World>(registry, *assets, corgi::WorldMode::Play);
        for (corgi::Module* item : modules) {
            item->addSystems(*world);
        }
    }
    ~Animation() {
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
        REQUIRE(assets->openIndex(labrador::IndexSource::Scan).ok());
    }
    // One frame of 16 pixels for each duration. Events are the names for the frames, empty for none.
    labrador::AssetRef<Clip> clip(const std::string& name, const std::vector<std::string>& durations, bool loop,
                                  const std::vector<std::string>& events = {}) {
        std::string frames;
        for (std::size_t i = 0; i < durations.size(); ++i) {
            frames += (i ? ", " : "") + std::string(R"({"region": [)") + std::to_string(i * 16) +
                      R"(, 0, 16, 16], "duration": )" + durations[i] +
                      (i < events.size() && !events[i].empty() ? ", \"event\": \"" + events[i] + "\"" : "") + "}";
        }
        write(name, R"({"format": "mutt.anim", "version": 1, "texture": {"path": "res://hero.png"}, "loop": )" +
                        std::string(loop ? "true" : "false") + ", \"frames\": [" + frames + "]}");
        return assets->load<Clip>("res://" + name);
    }
    Animator& animator(const labrador::AssetRef<Clip>& clip) {
        GameObject* object = world->scene().createObject("Hero");
        object->addComponent<dalmatian::SpriteRenderer>();
        auto* animator = object->addComponent<Animator>();
        REQUIRE(animator->setClip(clip).ok());
        return *animator;
    }
    void frame(float delta, bool paused = false) {
        corgi::FrameTime time;
        time.unscaledDelta = delta;
        time.delta = paused ? 0.0f : delta;
        time.paused = paused;
        for (const Phase phase : {Phase::Start, Phase::Animation, Phase::Structure}) {
            world->runPhase(phase, time);
        }
    }
    // Creates the components and shows the first frame.
    void begin() {
        frame(0);
        frame(0);
    }
};

// Notes the events of an animator in the order in which they arrive.
struct Heard {
    std::vector<std::string> names;
    explicit Heard(Animator& animator) {
        corgi::EventChannel& channel = animator.gameObject().events();
        corgi::Component& owner = animator.transform();
        channel.subscribe<AnimationEvent>(owner, [this](const AnimationEvent& event) { names.push_back(event.name); });
        channel.subscribe<AnimationFinished>(
            owner, [this](const AnimationFinished& event) { names.push_back("end of " + event.clip.path()); });
    }
};

// The number of the frame that is shown, or -1.
inline int shown(const Animator& animator) {
    const auto* sprite = animator.gameObject().getComponent<dalmatian::SpriteRenderer>();
    return sprite->region() ? static_cast<int>(sprite->region()->x) / 16 : -1;
}

}  // namespace mutt::poodle::test
