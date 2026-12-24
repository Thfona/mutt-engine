#include "mutt/greyhound/greyhound_module.h"

#include "mutt/collie/serialize.h"
#include "mutt/greyhound/window_service.h"

namespace mutt::greyhound {

using collie::Attr;

void GreyhoundModule::registerTypes(collie::TypeRegistry& registry) {
    registry_ = &registry;
    registry.struct_<TimeSettings>("TimeSettings")
        .description("The \"time\" section of the project file.")
        .property("fixedRate", &TimeSettings::fixedRate, Attr::min(1), Attr::max(1000),
                  Attr::tooltip("Fixed steps per second"))
        .property("maxFixedSteps", &TimeSettings::maxFixedSteps, Attr::min(1), Attr::max(1000),
                  Attr::tooltip("The most fixed steps in one frame. Beyond this, the game slows down"))
        .property("pauseWhenUnfocused", &TimeSettings::pauseWhenUnfocused,
                  Attr::tooltip("Pause the game while another window has the focus"));

    registry.event<FocusChanged>("FocusChanged")
        .description("Sent on the world channel when the window gets or loses the focus.")
        .property("focused", &FocusChanged::focused, Attr::tooltip("Whether the window has the focus now"));

    registry.service<TimeService>("Time")
        .description("The time of the game. Units are seconds.")
        .property("delta", &TimeService::delta, Attr::tooltip("Time since the last frame, after time scaling"))
        .property("unscaledDelta", &TimeService::unscaledDelta,
                  Attr::tooltip("Time since the last frame, without scaling or pausing"))
        .property("fixedDelta", &TimeService::fixedDelta, Attr::tooltip("Length of a fixed step"))
        .property("elapsed", &TimeService::elapsed, Attr::tooltip("Game time since the first scene started"))
        .property("timeScale", &TimeService::timeScale, &TimeService::setTimeScale,
                  Attr::tooltip("Speed of game time, from 0 upwards"))
        .property("paused", &TimeService::paused, Attr::tooltip("Whether the game is paused"))
        .method("setPaused", &TimeService::setPaused, {"paused"}, "Pauses or resumes from the next frame.");

    registry.service<GameService>("Game")
        .description("The running game.")
        .method("quit", &GameService::quit, {},
                "Ends the game after the current frame. In the editor, it stops play mode.");

    registerCursorMode(registry);
    registry.service<WindowService>("Window")
        .description("The window of the game.")
        .method("setFullscreen", &WindowService::setFullscreen, {"fullscreen"},
                "Fills the screen, or goes back to a window. In the editor, it only writes a message.")
        .method("isFullscreen", &WindowService::isFullscreen, {}, "Whether the game fills the screen.")
        .method("setCursor", &WindowService::setCursor, {"mode"},
                "Shows or hides the mouse cursor from the next frame: \"visible\", \"hidden\", or \"autoHide\", which "
                "hides it while the mouse is not used.")
        .method("cursor", &WindowService::cursor, {}, "When the mouse cursor is shown, as in setCursor.");
}

Result<void> GreyhoundModule::configure(const collie::Value& section) {
    MUTT_TRY_ASSIGN(settings_, collie::readStruct<TimeSettings>(*registry_, section, "time"));
    return {};
}

void GreyhoundModule::addSystems(corgi::World& world) {
    world.addService<TimeService>(settings_);
    world.addService<GameService>();
}

}  // namespace mutt::greyhound
