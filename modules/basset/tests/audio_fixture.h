#pragma once

#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "mutt/basset/audio_source.h"
#include "mutt/basset/basset_module.h"
#include "mutt/beagle/log.h"
#include "mutt/corgi/corgi_module.h"
#include "mutt/corgi/game_object.h"

namespace mutt::basset::test {

using Catch::Approx;
using corgi::GameObject;
using corgi::Phase;
using namespace newfoundland;

constexpr int frequency = 48000;
constexpr double frameTime = 1.0 / 60.0;
constexpr int frameSamples = 800;  // per channel

// A WAV file with one channel of floating-point samples.
inline std::string wav(const std::vector<float>& samples) {
    std::string file;
    const auto text = [&](const char* value) { file += value; };
    const auto number = [&](std::uint32_t value, int bytes) {
        for (int i = 0; i < bytes; ++i) {
            file += static_cast<char>((value >> (8 * i)) & 0xFF);
        }
    };
    const auto size = static_cast<std::uint32_t>(samples.size() * sizeof(float));
    text("RIFF");
    number(36 + size, 4);
    text("WAVEfmt ");
    number(16, 4);
    number(3, 2);  // floating point
    number(1, 2);
    number(frequency, 4);
    number(frequency * 4, 4);
    number(4, 2);
    number(32, 2);
    text("data");
    number(size, 4);
    const std::size_t start = file.size();
    file.resize(start + size);
    if (size > 0) {
        std::memcpy(file.data() + start, samples.data(), size);
    }
    return file;
}

// The same value throughout, so that the mixed samples show directly how loud it is.
inline std::string constant(float value, double seconds) {
    return wav(std::vector<float>(static_cast<std::size_t>(std::llround(seconds * frequency)), value));
}

// Remembers the sounds that finished on its object.
class Listener final : public corgi::Component {
public:
    int finished = 0;
    std::function<void()> onFinished;

protected:
    void OnCreate() override {
        gameObject().events().subscribe<SoundFinished>(*this, [this](const SoundFinished&) {
            ++finished;
            if (onFinished) {
                onFinished();
            }
        });
    }
};

// A world with sounds and no device. A project folder holds the files.
struct Audio {
    NullPlatform platform;
    std::shared_ptr<beagle::MemorySink> log = std::make_shared<beagle::MemorySink>();
    collie::TypeRegistry registry;
    BassetModule module{platform};
    std::string folder = (std::filesystem::temp_directory_path() / ("mutt-basset-" + Id64::random().toString())).generic_string();
    std::unique_ptr<labrador::AssetManager> assets;
    std::unique_ptr<corgi::World> world;
    corgi::FrameTime time;
    // Of the left channel, in the last call of run.
    std::vector<float> heard;
    std::vector<float> heardRight;

    explicit Audio(const std::string& section = "{}") {
        basenji::setMainThread();
        beagle::logger().addSink(log);
        REQUIRE(platform.files().createFolder(folder).ok());
        corgi::CorgiModule core;
        core.registerTypes(registry);
        module.registerTypes(registry);
        registry.component<Listener>("Listener").description("For tests.");
        const auto finished = registry.finish();
        INFO((finished ? std::string() : finished.error().text()));
        REQUIRE(finished.ok());
        assets = std::make_unique<labrador::AssetManager>(platform.files(), labrador::AssetFolders{folder, folder});
        module.registerLoaders(*assets);
        REQUIRE(assets->openIndex(labrador::IndexSource::Scan).ok());
        REQUIRE(module.configure(*collie::parse(section)).ok());
        world = std::make_unique<corgi::World>(registry, *assets);
        module.addSystems(*world);
        time.delta = time.unscaledDelta = static_cast<float>(frameTime);
    }
    ~Audio() {
        world.reset();
        assets.reset();
        beagle::logger().removeSink(log.get());
        std::error_code ignored;
        std::filesystem::remove_all(folder, ignored);
    }
    Audio(const Audio&) = delete;
    Audio& operator=(const Audio&) = delete;

    AudioService& service() { return *world->service<AudioService>(); }

    labrador::AssetRef<AudioClip> add(const std::string& name, const std::string& bytes,
                                      const std::string& settings = "{}") {
        REQUIRE(platform.files().writeAtomic(folder + "/" + name, bytes).ok());
        assets->refresh();
        const std::string path = "res://" + name;
        if (settings != "{}") {
            REQUIRE(assets->writeSettings(path, *collie::parse(settings)->asObject()).ok());
        }
        return assets->load<AudioClip>(path);
    }
    labrador::AssetRef<AudioClip> addFile(const std::string& name, const std::string& settings = "{}") {
        std::filesystem::copy_file(std::string(MUTT_AUDIO_FILES) + "/" + name, folder + "/" + name);
        assets->refresh();
        const std::string path = "res://" + name;
        if (settings != "{}") {
            REQUIRE(assets->writeSettings(path, *collie::parse(settings)->asObject()).ok());
        }
        return assets->load<AudioClip>(path);
    }

    // Runs one frame first, so that the source is active.
    AudioSource& source(labrador::AssetRef<AudioClip> clip, const std::string& name = "Source") {
        GameObject& object = *world->scene().createObject(name);
        object.addComponent<Listener>();
        AudioSource& source = *object.addComponent<AudioSource>();
        source.setClip(std::move(clip));
        run();
        return source;
    }
    static int finished(const corgi::Component& source) { return source.gameObject().getComponent<Listener>()->finished; }

    void run(int frames = 1) {
        heard.clear();
        heardRight.clear();
        for (int i = 0; i < frames; ++i) {
            platform.pumpEvents();
            for (const Phase phase : {Phase::Input, Phase::Start, Phase::Update, Phase::Structure, Phase::Render}) {
                world->runPhase(phase, time);
            }
            const auto mixed = service().mixed();
            for (std::size_t sample = 0; sample < mixed.size(); sample += 2) {
                heard.push_back(mixed[sample]);
                heardRight.push_back(mixed[sample + 1]);
            }
        }
    }
    // The last sample.
    float level() const { return heard.empty() ? 0.0f : heard.back(); }
    float rightLevel() const { return heardRight.empty() ? 0.0f : heardRight.back(); }
    void pauseGame(bool paused) {
        time.paused = paused;
        time.delta = paused ? 0.0f : time.unscaledDelta;
    }
};

}  // namespace mutt::basset::test
