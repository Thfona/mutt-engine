#pragma once

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include "mutt/basenji/assert.h"
#include "mutt/beagle/log.h"
#include "mutt/corgi/corgi_module.h"

namespace mutt::corgi::test {

using Lines = std::vector<std::string>;

// Writes the name of its object and every callback to a shared list.
class Recorder : public Component {
public:
    static inline Lines calls;
    // Runs inside a callback, for example "OnUpdate".
    std::function<void(const std::string&)> hook;
    int number = 0;
    std::string text;
    Handle<GameObject> target;
    Handle<Component> other;
    std::vector<Handle<GameObject>> list;

protected:
    void OnCreate() override { record("OnCreate"); }
    void OnEnable() override { record("OnEnable"); }
    void OnStart() override { record("OnStart"); }
    void OnFixedUpdate(float) override { record("OnFixedUpdate"); }
    void OnUpdate(float) override { record("OnUpdate"); }
    void OnDisable() override { record("OnDisable"); }
    void OnDestroy() override { record("OnDestroy"); }

private:
    void record(const std::string& callback) {
        calls.push_back(gameObject().name() + " " + callback);
        if (hook) {
            hook(callback);
        }
    }
};

class EarlyRecorder final : public Recorder {};
// Dependent needs a Middle, which needs a Recorder.
class Middle final : public Component {};
class Dependent final : public Component {};

struct Ping {
    int number = 0;
};
struct Pong {
    int number = 0;
    Handle<GameObject> sender;
};

struct Fixture {
    newfoundland::FileSystem files;
    std::filesystem::path root = std::filesystem::temp_directory_path() / ("mutt-world-" + Id64::random().toString());
    std::shared_ptr<beagle::MemorySink> log = std::make_shared<beagle::MemorySink>();
    collie::TypeRegistry registry;
    labrador::AssetManager assets{files, {root.generic_string(), (root / "user").generic_string()}};
    std::unique_ptr<World> world;

    explicit Fixture(WorldMode mode = WorldMode::Play) {
        basenji::setMainThread();
        beagle::logger().addSink(log);
        std::filesystem::create_directories(root);
        CorgiModule module;
        module.registerTypes(registry);
        module.registerLoaders(assets);
        registry.component<Recorder>("Recorder")
            .property("number", &Recorder::number)
            .property("text", &Recorder::text)
            .property("target", &Recorder::target)
            .property("other", &Recorder::other)
            .property("list", &Recorder::list);
        registry.component<EarlyRecorder>("EarlyRecorder").base<Recorder>().executionOrder(-10);
        registry.component<Dependent>("Dependent").requires_<Middle>();
        registry.component<Middle>("Middle").requires_<Recorder>();
        registry.event<Ping>("Ping").property("number", &Ping::number);
        registry.event<Pong>("Pong").property("number", &Pong::number).property("sender", &Pong::sender);
        REQUIRE(registry.finish().ok());
        world = std::make_unique<World>(registry, assets, mode);
        Recorder::calls.clear();
    }
    ~Fixture() {
        world.reset();
        beagle::logger().removeSink(log.get());
        std::error_code ignored;
        std::filesystem::remove_all(root, ignored);
    }

    Scene& scene() { return world->scene(); }
    Recorder* add(const std::string& name, GameObject* parent = nullptr) {
        return scene().createObject(name, parent)->addComponent<Recorder>();
    }
    void frame(int fixedSteps = 1, bool paused = false) {
        FrameTime time;
        time.unscaledDelta = 0.1f;
        time.delta = paused ? 0.0f : 0.1f;
        time.paused = paused;
        world->runPhase(Phase::Input, time);
        world->runPhase(Phase::Start, time);
        for (int i = 0; i < fixedSteps; ++i) {
            world->runPhase(Phase::FixedUpdate, time);
            world->runPhase(Phase::Physics, time);
            world->runPhase(Phase::PhysicsEvents, time);
        }
        for (Phase phase : {Phase::Update, Phase::Animation, Phase::Camera, Phase::Structure, Phase::Render}) {
            world->runPhase(phase, time);
        }
    }
    // The callbacks since the last call.
    Lines take() { return std::exchange(Recorder::calls, {}); }
    void write(const std::string& name, const std::string& text) const {
        REQUIRE(files.writeAtomic((root / name).generic_string(), text).ok());
    }
};

}  // namespace mutt::corgi::test
