#include "mutt/engine/window_settings.h"

#include "mutt/collie/serialize.h"

namespace mutt {

void registerWindowSettings(collie::TypeRegistry& registry) {
    using collie::Attr;
    registry.struct_<WindowSettings>("WindowSettings")
        .description("The \"window\" section of the project file.")
        .property("title", &WindowSettings::title, Attr::tooltip("The name of the project if empty"))
        .property("width", &WindowSettings::width, Attr::min(1), Attr::max(16384))
        .property("height", &WindowSettings::height, Attr::min(1), Attr::max(16384))
        .property("resizable", &WindowSettings::resizable, Attr::tooltip("The player can resize the window"))
        .property("fullscreen", &WindowSettings::fullscreen, Attr::tooltip("Fills the screen without a border"))
        .property("vsync", &WindowSettings::vsync, Attr::tooltip("Waits for the display, which avoids tearing"))
        .property("maxFps", &WindowSettings::maxFps, Attr::min(0), Attr::max(greyhound::WindowService::highestMaxFps),
                  Attr::tooltip("The most frames per second, or 0 for no limit"))
        .property("cursor", &WindowSettings::cursor,
                  Attr::tooltip("When the mouse cursor is shown. With autoHide, it is hidden while the mouse is not used"));
}

Result<WindowSettings> readWindowSettings(const Project& project) {
    collie::TypeRegistry registry;
    greyhound::registerCursorMode(registry);
    registerWindowSettings(registry);
    MUTT_TRY(registry.finish());
    MUTT_TRY_ASSIGN(WindowSettings settings,
                    collie::readStruct<WindowSettings>(registry, project.section("window"), "window"));
    if (settings.title.empty()) {
        settings.title = project.name;
    }
    return settings;
}

}  // namespace mutt
