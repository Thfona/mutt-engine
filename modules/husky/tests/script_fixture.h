#pragma once

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <chrono>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "mutt/basenji/assert.h"
#include "mutt/beagle/log.h"
#include "mutt/corgi/corgi_module.h"
#include "mutt/corgi/game_object.h"
#include "mutt/corgi/world.h"
#include "mutt/husky/husky_module.h"
#include "mutt/husky/reference.h"
#include "mutt/husky/script.h"
#include "mutt/husky/script_service.h"

namespace mutt::husky::test {

using Catch::Matchers::ContainsSubstring;
using corgi::GameObject;
using corgi::Phase;
using Lines = std::vector<std::string>;
using Files = std::map<std::string, std::string>;

enum class Mood { Calm, Angry };
struct Options {
    std::vector<std::string> tags;
    std::optional<Handle<GameObject>> target;
    Mood mood = Mood::Calm;
};
struct Report {
    float number = 0.0f;
    Options options;
};

// Has a property of every kind.
class Sample final : public corgi::Component {
public:
    bool flag = false;
    std::int32_t count = 0;
    float speed = 1.0f;
    std::string text;
    Vec2 vector;
    Rect rect;
    std::optional<Rect> region;
    Color color;
    Mood mood = Mood::Calm;
    std::vector<Vec2> points;
    Handle<GameObject> target;
    Handle<corgi::Component> partner;
    labrador::AssetRef<ScriptAsset> asset;
    int fixed = 7;

    std::tuple<std::int32_t, std::int32_t> split(float value) const {
        return {static_cast<std::int32_t>(value), static_cast<std::int32_t>(value * 10.0f) % 10};
    }
    Result<Report> report(float number, std::optional<Options> options) const {
        if (number < 0.0f) {
            return Error(ErrorCode::InvalidArgument, "the number is negative");
        }
        return Report{number, options.value_or(Options{})};
    }

protected:
    corgi::Callbacks callbacks() const override { return corgi::Callbacks::None; }
};
class Special final : public corgi::Component {};

class Meter final : public collie::Reflected {
public:
    float level = 0.5f;
    std::vector<std::string> names() const { return {"a", "b"}; }
    std::optional<Vec2> find(const std::string& name) const {
        return name == "a" ? std::optional(Vec2{1, 2}) : std::nullopt;
    }
};
struct Bang {
    Handle<GameObject> source{};
    float power = 1.0f;
};

struct TestModule final : corgi::Module {
    std::string_view name() const override { return "test"; }
    void registerTypes(collie::TypeRegistry& registry) override {
        using collie::Attr;
        registry.enum_<Mood>("Mood").value("calm", Mood::Calm).value("angry", Mood::Angry);
        registry.struct_<Options>("Options")
            .property("tags", &Options::tags)
            .property("target", &Options::target)
            .property("mood", &Options::mood);
        registry.struct_<Report>("Report").property("number", &Report::number).property("options", &Report::options);
        registry.component<Sample>("Sample")
            .property("flag", &Sample::flag)
            .property("count", &Sample::count)
            .property("speed", &Sample::speed, Attr::min(0), Attr::max(10))
            .property("text", &Sample::text)
            .property("vector", &Sample::vector)
            .property("rect", &Sample::rect)
            .property("region", &Sample::region)
            .property("color", &Sample::color)
            .property("mood", &Sample::mood)
            .property("points", &Sample::points)
            .property("target", &Sample::target)
            .property("partner", &Sample::partner)
            .property("asset", &Sample::asset)
            .property("fixed", &Sample::fixed, Attr::readOnly())
            .method("split", &Sample::split, {"value"}, "")
            .method("report", &Sample::report, {"number", "options"}, "");
        registry.component<Special>("Special");
        registry.service<Meter>("Meter")
            .property("level", &Meter::level)
            .method("names", &Meter::names, {}, "")
            .method("keep", [](Meter&, const collie::PlainData&) {}, {"data"}, "")
            .method("find", &Meter::find, {"name"}, "");
        registry.event<Bang>("Bang").property("source", &Bang::source).property("power", &Bang::power);
    }
    void addSystems(corgi::World& world) override { world.addService<Meter>(); }
};

struct Scene {
    static inline std::chrono::system_clock::time_point now{};
    newfoundland::FileSystem files;
    std::filesystem::path root = std::filesystem::temp_directory_path() / ("mutt-husky-" + Id64::random().toString());
    std::shared_ptr<beagle::MemorySink> log = std::make_shared<beagle::MemorySink>();
    collie::TypeRegistry registry;
    std::unique_ptr<labrador::AssetManager> assets;
    std::unique_ptr<corgi::World> world;

    explicit Scene(const Files& scripts = {}, corgi::WorldMode mode = corgi::WorldMode::Play) {
        basenji::setMainThread();
        beagle::logger().setClock([] { return now; });
        beagle::logger().addSink(log);
        std::filesystem::create_directories(root / "user");
        for (const auto& [name, text] : scripts) {
            std::filesystem::create_directories((root / name).parent_path());
            REQUIRE(files.writeAtomic((root / name).generic_string(), text).ok());
        }
        corgi::CorgiModule core;
        HuskyModule husky;
        TestModule test;
        const std::vector<corgi::Module*> modules{&core, &husky, &test};
        for (corgi::Module* module : modules) {
            module->registerTypes(registry);
        }
        REQUIRE(registry.finish().ok());
        assets = std::make_unique<labrador::AssetManager>(
            files, labrador::AssetFolders{root.generic_string(), (root / "user").generic_string()});
        for (corgi::Module* module : modules) {
            module->registerLoaders(*assets);
        }
        REQUIRE(assets->openIndex(labrador::IndexSource::Scan).ok());
        world = std::make_unique<corgi::World>(registry, *assets, mode);
        for (corgi::Module* module : modules) {
            module->addSystems(*world);
        }
    }
    ~Scene() {
        world.reset();
        assets.reset();
        beagle::logger().removeSink(log.get());
        // The logger forgets which messages repeated, so that no summary of them reaches the next test.
        for (int i = 0; i < 2; ++i) {
            now += std::chrono::hours(1);
            beagle::logger().flushRepeated();
        }
        std::error_code ignored;
        std::filesystem::remove_all(root, ignored);
    }

    GameObject& object(const std::string& name, GameObject* parent = nullptr) {
        return *world->scene().createObject(name, parent);
    }
    Script& script(GameObject& object, const std::string& path) {
        auto* script = object.addComponent<Script>();
        REQUIRE(script->setScript(assets->load<ScriptAsset>(path)).ok());
        return *script;
    }
    void frame(float delta = 1.0f / 60.0f) {
        corgi::FrameTime time;
        time.delta = time.unscaledDelta = delta;
        for (const Phase phase : {Phase::Input, Phase::Start, Phase::FixedUpdate, Phase::Physics, Phase::PhysicsEvents,
                                  Phase::Update, Phase::Animation, Phase::Camera, Phase::Structure, Phase::Render}) {
            world->runPhase(phase, time);
        }
    }
    // Runs code and fails the test if it raises an error.
    void run(const std::string& code) {
        const auto result = world->service<ScriptService>()->run(code, "test");
        INFO((result ? std::string() : result.error().text()));
        REQUIRE(result.ok());
    }
    // The error that the code raises.
    std::string errorOf(const std::string& code) {
        const auto result = world->service<ScriptService>()->run(code, "test");
        return result ? "no error" : result.error().text();
    }
    // What scripts printed since the last call, without the place.
    Lines printed() {
        Lines lines;
        for (const beagle::LogMessage& message : log->messages()) {
            if (message.category == "script") {
                const std::size_t place = message.text.find(": ");
                lines.push_back(message.severity == beagle::Severity::Error || place == std::string::npos
                                    ? message.text
                                    : message.text.substr(place + 2));
            }
        }
        log->clear();
        return lines;
    }
};

}  // namespace mutt::husky::test
