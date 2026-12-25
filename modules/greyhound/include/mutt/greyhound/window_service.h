#pragma once

#include <functional>
#include <optional>

#include "mutt/collie/registry.h"
#include "mutt/corgi/world.h"
#include "mutt/newfoundland/platform.h"

// See docs/specs/greyhound.md §5.3.

namespace mutt::greyhound {

enum class CursorMode {
    Visible,
    Hidden,
    AutoHide,  // hidden while the mouse is not used
};
void registerCursorMode(collie::TypeRegistry& registry);

// Whether frames wait for the display. The GPU decides that, which this module does not know.
struct VerticalSync {
    std::function<bool()> isOn;
    std::function<Result<void>(bool)> set;
};

// What the window of a game starts with.
struct WindowOptions {
    CursorMode cursor = CursorMode::Visible;
    int maxFps = 0;
    VerticalSync verticalSync{};  // without it, frames never wait
};

// The window of the game. What scripts know as Window.
class WindowService final : public collie::Reflected {
public:
    // The platform must outlive the service. Only a world that plays changes the window or the cursor.
    WindowService(const corgi::World& world, newfoundland::Platform& platform, newfoundland::WindowId window,
                  WindowOptions options);
    ~WindowService() override;

    // In place of a window with a title bar. Logs a message if it is not possible, as in the editor.
    void setFullscreen(bool fullscreen);
    bool isFullscreen() const { return platform_.isFullscreen(window_); }

    // Counts from the next frame. The cursor is always visible while another window has the focus.
    void setCursor(CursorMode mode);
    CursorMode cursor() const { return cursor_; }

    // Logs a message if it is not possible, and vsync tells what is really the case.
    void setVsync(bool on);
    bool vsync() const { return verticalSync_.isOn && verticalSync_.isOn(); }

    // The most frames per second, or 0 for no limit. The program that runs the game keeps to it.
    static constexpr int highestMaxFps = 1000;
    Result<void> setMaxFps(int fps);
    int maxFps() const { return maxFps_; }

    // Once per frame, with real time.
    void update(float seconds);

private:
    newfoundland::Platform& platform_;
    newfoundland::WindowId window_;
    CursorMode cursor_;
    int maxFps_;
    VerticalSync verticalSync_;
    bool plays_;
    bool focused_ = true;
    float idle_ = 0.0f;  // seconds since the mouse was used
    std::optional<bool> visible_{};
};

// Adds the service, and the system that updates it.
void addWindow(corgi::World& world, newfoundland::Platform& platform, newfoundland::WindowId window,
               WindowOptions options);

}  // namespace mutt::greyhound
