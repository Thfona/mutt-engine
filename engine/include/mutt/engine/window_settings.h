#pragma once

#include <string>

#include "mutt/collie/registry.h"
#include "mutt/engine/project.h"
#include "mutt/greyhound/window_service.h"

namespace mutt {

// The "window" section of the project file. See docs/specs/mutt.md §6.1.
struct WindowSettings {
    std::string title;
    int width = 1280;
    int height = 720;
    bool resizable = true;
    bool fullscreen = false;
    bool vsync = true;
    int maxFps = 0;  // 0 is no limit
    greyhound::CursorMode cursor = greyhound::CursorMode::Visible;
};

// The registry also needs greyhound::CursorMode, which is one of the types of Greyhound.
void registerWindowSettings(collie::TypeRegistry& registry);
// The window opens before the modules start, so this does not need an engine. Unknown entries are ignored without a
// word, because the engine reports them when it reads the settings.
Result<WindowSettings> readWindowSettings(const Project& project);
void warnOfUnknownWindowSettings(const Project& project);

}  // namespace mutt
