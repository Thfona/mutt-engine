#pragma once

#include <chrono>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "mutt/basenji/jobs.h"
#include "mutt/collie/registry.h"
#include "mutt/corgi/module.h"
#include "mutt/corgi/world.h"
#include "mutt/dalmatian/gpu_device.h"
#include "mutt/engine/project.h"
#include "mutt/greyhound/game_loop.h"
#include "mutt/labrador/asset_manager.h"
#include "mutt/newfoundland/platform.h"

namespace mutt {

struct EngineOptions {
    Project project;
    // Must outlive the engine. Without one, nothing is drawn.
    dalmatian::GpuDevice* gpu = nullptr;
    // Of the game, if it has one. In the editor, the platform stands for it.
    newfoundland::WindowId window = newfoundland::WindowId::None;
    // user://. By default, the player's data folder for this project.
    std::string userFolder;
    // Development builds read the asset folder, and release builds read the saved index.
    labrador::IndexSource indexSource = MUTT_DEV ? labrador::IndexSource::Scan : labrador::IndexSource::Saved;
    // Threads for background work. Without any, it runs on the main thread, in the same order every time.
    int workers = JobSystem::defaultWorkers();
    // How long a script may run without a pause before it is stopped, or zero for no limit. By default, only development
    // builds have one.
    std::optional<std::chrono::milliseconds> scriptTimeLimit{};
    // The modules of a game with C++ code. They start after the engine's own.
    std::vector<std::unique_ptr<corgi::Module>> modules;
};

// Owns the modules and starts them in order. See docs/specs/mutt.md §2.
class Engine {
public:
    static Result<std::unique_ptr<Engine>> create(newfoundland::Platform& platform, EngineOptions options);
    // Every world must have been destroyed.
    ~Engine();
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;

    std::unique_ptr<corgi::World> createWorld(corgi::WorldMode mode = corgi::WorldMode::Play);

    const Project& project() const { return project_; }
    // Takes over new settings, for the editor. Worlds that exist keep the old ones. After an error, nothing has changed.
    Result<void> setProject(Project project);
    // The modules that the project lists and this program was built without. Their components are kept, but do nothing.
    std::vector<std::string> missingModules() const;
    const collie::TypeRegistry& registry() const { return registry_; }
    labrador::AssetManager& assets() { return *assets_; }
    greyhound::GameLoop& loop() { return loop_; }

private:
    explicit Engine(newfoundland::Platform& platform) : platform_(platform), loop_(platform) {}
    Result<void> start(EngineOptions options);
    Result<void> configure(const Project& project);

    newfoundland::Platform& platform_;
    greyhound::GameLoop loop_;
    Project project_;
    newfoundland::WindowId window_ = newfoundland::WindowId::None;
    dalmatian::GpuDevice* gpu_ = nullptr;
    collie::TypeRegistry registry_;
    std::unique_ptr<dalmatian::GpuDevice> nullGpu_;
    // Assets are freed before the modules that made them.
    std::vector<std::unique_ptr<corgi::Module>> modules_;
    std::unique_ptr<labrador::AssetManager> assets_;
    // Jobs use the assets, so they end first.
    std::unique_ptr<JobSystem> jobs_;
};

}  // namespace mutt
