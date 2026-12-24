#pragma once

#include <memory>
#include <string>
#include <vector>

#include "mutt/basenji/math.h"
#include "mutt/beagle/profiler.h"
#include "mutt/collie/value.h"
#include "mutt/newfoundland/file_system.h"
#include "mutt/shepherd/transform_tool.h"

// Creating projects, and what the editor remembers about them. See docs/specs/shepherd.md §2.1.

namespace mutt::shepherd {

// The content of a new scene.
collie::Object sceneWithCamera();

// Writes a capture of the game into the project's cache, and returns the path of the file.
Result<std::string> saveCapture(const newfoundland::FileSystem& files, const std::string& projectFolder,
                                const beagle::ProfileCapture& capture);

// Creates a project with one scene. The folder is created if it is missing, and refused if there is anything in it.
Result<void> createProject(const newfoundland::FileSystem& files, const std::string& folder, const std::string& name);

struct RecentProject {
    std::string name;
    std::string folder;
    friend bool operator==(const RecentProject&, const RecentProject&) = default;
};

// In the user's data folder. A file that is missing or cannot be read gives an empty list.
class RecentProjects {
public:
    static constexpr std::size_t limit = 20;

    void load(const newfoundland::FileSystem& files, const std::string& userFolder);
    Result<void> save(const newfoundland::FileSystem& files, const std::string& userFolder) const;

    // From the most recently opened to the oldest.
    const std::vector<RecentProject>& list() const { return list_; }
    void add(RecentProject project);
    void remove(const std::string& folder);

private:
    std::vector<RecentProject> list_;
};

// Kept for each project in .mutt-cache/editor.json.
struct ProjectState {
    std::string scene{};
    Vec2 viewPosition{};
    float viewHeight = 12.0f;
    bool showGrid = true;
    bool showIcons = true;
    bool showColliders = true;
    bool showLighting = true;
    // The name of one of gameSizes.
    std::string gameSize{};
    HandleAxes axes = HandleAxes::World;
    SnapSettings snap{};
    std::string exportFolder{};  // empty for the default
    friend bool operator==(const ProjectState&, const ProjectState&) = default;
};
// The defaults if there is none, or for entries that make no sense.
ProjectState loadProjectState(const newfoundland::FileSystem& files, const std::string& projectFolder);
Result<void> saveProjectState(const newfoundland::FileSystem& files, const std::string& projectFolder,
                              const ProjectState& state);

// Held while a project is open. Unavailable if another copy of the editor has it.
Result<std::unique_ptr<newfoundland::FileLock>> lockProject(const newfoundland::FileSystem& files,
                                                            const std::string& projectFolder);

}  // namespace mutt::shepherd
