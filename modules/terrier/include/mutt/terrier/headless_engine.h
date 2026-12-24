#pragma once

#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "mutt/basenji/assert.h"
#include "mutt/beagle/log.h"
#include "mutt/engine/engine.h"
#include "mutt/newfoundland/platform.h"

// Runs a whole game without a window or GPU. See docs/specs/terrier.md §2.

namespace mutt::terrier {

struct HeadlessOptions {
    // Runs this project, or an exported game. It is not changed, apart from missing .meta files and the asset index.
    std::string projectFolder{};
    // Copies this project to a temporary folder first, so that tests can share it.
    std::string copyOf{};
    // Where saves go. A temporary folder if it is empty.
    std::string userFolder{};
    // Without a project folder, a temporary project is made of these files, such as {"level.scene", "..."}. A
    // project.mutt is added if there is none.
    std::map<std::string, std::string> files{};
    std::vector<std::unique_ptr<corgi::Module>> modules{};
    // Must outlive the engine. Without one, nothing is drawn.
    dalmatian::GpuDevice* gpu = nullptr;
    // Without threads, background work always takes the same number of frames.
    int workers = 0;
};

// Time is supplied by the test, so results never depend on the speed of the machine. A failed assertion throws, which
// fails the test. Failing to start throws as well.
class HeadlessEngine {
public:
    explicit HeadlessEngine(HeadlessOptions options = {});
    ~HeadlessEngine();
    HeadlessEngine(const HeadlessEngine&) = delete;
    HeadlessEngine& operator=(const HeadlessEngine&) = delete;

    // Loads a scene at once, instead of in step 6 of a frame. Throws if it fails.
    corgi::World& loadScene(const std::string& path);
    // Runs frames of this length.
    void run(int frames, double secondsPerFrame = 1.0 / 60.0);
    // The input stays pressed until it is released. Names are those of the project file, such as "key:Space".
    void press(std::string_view input) { setPressed(input, true); }
    void release(std::string_view input) { setPressed(input, false); }

    // nullptr if there is no such object.
    corgi::GameObject* find(std::string_view name) { return world().scene().find(name); }
    corgi::World& world() { return *world_; }
    Engine& engine() { return *engine_; }
    newfoundland::NullPlatform& platform() { return *platform_; }
    beagle::MemorySink& log() { return *log_; }
    // Whether the last frame asked the game to end.
    bool quitRequested() const { return quit_; }
    const std::string& projectFolder() const { return folder_; }

private:
    void setPressed(std::string_view input, bool pressed);

    std::shared_ptr<beagle::MemorySink> log_ = std::make_shared<beagle::MemorySink>();
    std::unique_ptr<newfoundland::NullPlatform> platform_ = newfoundland::createNullPlatform();
    std::string temporary_;
    std::string folder_;
    std::unique_ptr<Engine> engine_;
    std::unique_ptr<corgi::World> world_;
    bool quit_ = false;
};

}  // namespace mutt::terrier
