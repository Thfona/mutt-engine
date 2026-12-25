#pragma once

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "mutt/beagle/log.h"
#include "mutt/corgi/module.h"
#include "mutt/dalmatian/gpu_device.h"
#include "mutt/engine/engine.h"
#include "mutt/newfoundland/platform.h"
#include "mutt/shepherd/scene_objects.h"

// The project that the tools work on. See docs/specs/kelpie.md §2 and §4.

namespace mutt::kelpie {

struct WorkspaceOptions {
    std::string folder;
    bool readOnly = false;
    // "d3d12", "vulkan", or empty.
    std::string gpu{};
    // Pictures are not possible then, as on a computer without a graphics card.
    bool withoutGpu = false;
    // The modules of a game with C++ code. Called whenever the project is opened.
    std::function<std::vector<std::unique_ptr<corgi::Module>>()> modules{};
};

class Workspace {
public:
    explicit Workspace(WorkspaceOptions options);
    ~Workspace();
    Workspace(const Workspace&) = delete;
    Workspace& operator=(const Workspace&) = delete;

    // Before each tool: opens the project if it is not open, or if its settings have changed, and takes over what other
    // programs have done to its files.
    Result<void> update();

    // --- After a successful update ---

    Engine& engine() const { return *engine_; }
    // What was wrong when the project was opened.
    const std::vector<std::string>& problems() const { return problems_; }
    // Why pictures are not possible, if that is so.
    Result<dalmatian::GpuDevice*> gpu() const;
    const WorkspaceOptions& options() const { return options_; }
    const newfoundland::FileSystem& files() const { return platform_->files(); }

    // Where a file of the project is, whether it exists or not. Refuses everything that is not in the project, also if
    // only a link leads there, and hidden files and folders.
    Result<std::string> realPath(const std::string& path) const;
    // Reads a file, and remembers that the assistant knows this version.
    Result<std::string> readText(const std::string& path);
    // The content of a scene or prefab, as it is in the file.
    Result<std::unique_ptr<shepherd::SceneObjects>> open(const std::string& path);

    // The text of every file that the assistant has read or written, by its path, as it was then.
    std::map<std::string, std::string>& knownTexts() { return known_; }
    // The text of a file that is about to be changed. Refused if it is not the one that the assistant knows, so that no
    // work of others is lost.
    Result<std::string> textToChange(const std::string& path) const;

private:
    Result<void> start();

    WorkspaceOptions options_;
    std::unique_ptr<newfoundland::Platform> platform_;
    std::unique_ptr<dalmatian::GpuDevice> gpu_;
    std::string gpuProblem_;
    std::unique_ptr<Engine> engine_;
    std::optional<newfoundland::FileStamp> projectStamp_;
    std::vector<std::string> problems_;
    std::map<std::string, std::string> known_;
};

// Finds an object by its ID, or by its path in the tree, such as "Level/Player". The beginning of the path can be left
// out if only one object fits.
Result<corgi::GameObject*> findObject(const shepherd::SceneObjects& scene, const std::string& name);
// "Level/Player"
std::string pathOf(const corgi::GameObject& object);

// Collects the warnings and errors that are logged while it exists.
class LogWatch {
public:
    LogWatch();
    ~LogWatch();
    LogWatch(const LogWatch&) = delete;
    LogWatch& operator=(const LogWatch&) = delete;

    // One line for each, without repetitions. Only the first ones if there are many.
    std::vector<std::string> lines() const;

private:
    std::shared_ptr<beagle::MemorySink> sink_;
};

}  // namespace mutt::kelpie
