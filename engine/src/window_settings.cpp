#include "mutt/engine/window_settings.h"

#include "mutt/beagle/log.h"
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

namespace {

Result<void> registerTypes(collie::TypeRegistry& registry) {
    greyhound::registerCursorMode(registry);
    registerWindowSettings(registry);
    return registry.finish();
}

// The names of the entries that no setting has.
std::vector<std::string> unknownEntries(const collie::TypeRegistry& registry, const collie::Value& section) {
    std::vector<std::string> names;
    const collie::TypeInfo* type = registry.findByName("WindowSettings");
    if (const collie::Object* object = section.asObject()) {
        for (const auto& entry : *object) {
            if (!type->findProperty(entry.first)) {
                names.push_back(entry.first);
            }
        }
    }
    return names;
}

}  // namespace

void warnOfUnknownWindowSettings(const Project& project) {
    collie::TypeRegistry registry;
    if (registerTypes(registry)) {
        for (const std::string& name : unknownEntries(registry, project.section("window"))) {
            MUTT_LOG_WARN("engine", "window: unknown entry \"{}\" is ignored", name);
        }
    }
}

Result<WindowSettings> readWindowSettings(const Project& project) {
    collie::TypeRegistry registry;
    MUTT_TRY(registerTypes(registry));
    collie::Value section = project.section("window");
    if (const collie::Object* object = section.asObject()) {
        collie::Object known = *object;
        for (const std::string& name : unknownEntries(registry, section)) {
            known.erase(name);
        }
        section = std::move(known);
    }
    MUTT_TRY_ASSIGN(WindowSettings settings, collie::readStruct<WindowSettings>(registry, section, "window"));
    if (settings.title.empty()) {
        settings.title = project.name;
    }
    return settings;
}

}  // namespace mutt
