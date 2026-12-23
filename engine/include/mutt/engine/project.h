#pragma once

#include <string>
#include <vector>

#include "mutt/basenji/result.h"
#include "mutt/collie/value.h"
#include "mutt/newfoundland/file_system.h"

namespace mutt {

inline constexpr int projectVersion = 1;

// The content of project.mutt. See docs/specs/mutt.md §6.
struct Project {
    std::string folder;
    std::string name;
    std::string startScene;
    // The C++ modules that the project needs, besides those of the engine.
    std::vector<std::string> modules;
    collie::Object sections;

    // An empty object if the section is missing.
    collie::Value section(std::string_view key) const;
};

// Reads the content of a project file. The folder stays empty.
Result<Project> parseProject(const std::string& text);
Result<Project> loadProject(const newfoundland::FileSystem& files, const std::string& folder);

}  // namespace mutt
