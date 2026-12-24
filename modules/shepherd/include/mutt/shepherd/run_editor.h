#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "mutt/corgi/module.h"
#include "mutt/shepherd/editor_module.h"

namespace mutt::shepherd {

// What a game with C++ code adds to its own copy of the editor (DEC-038).
struct EditorHost {
    // Called whenever a project is opened, because an engine owns its modules.
    std::function<std::vector<std::unique_ptr<corgi::Module>>()> modules{};
    std::function<std::vector<std::unique_ptr<EditorModule>>()> editorModules{};
};

// Runs the visual editor until it is closed, and returns the exit code of the program. The arguments do not include the
// name of the program. See docs/specs/shepherd.md §2.1.
int runEditor(const std::vector<std::string>& arguments, EditorHost host = {});

}  // namespace mutt::shepherd
