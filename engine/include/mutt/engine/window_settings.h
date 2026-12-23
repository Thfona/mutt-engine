#pragma once

#include <string>

#include "mutt/collie/registry.h"
#include "mutt/engine/project.h"

namespace mutt {

// The "window" section of the project file. See docs/specs/mutt.md §6.1.
struct WindowSettings {
    std::string title;
    int width = 1280;
    int height = 720;
    bool resizable = true;
    bool fullscreen = false;
    bool vsync = true;
};

void registerWindowSettings(collie::TypeRegistry& registry);
// The window opens before the modules start, so this does not need an engine.
Result<WindowSettings> readWindowSettings(const Project& project);

}  // namespace mutt
