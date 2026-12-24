#pragma once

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

// The window of the game. What scripts know as Window.
class WindowService final : public collie::Reflected {
public:
    // The platform must outlive the service. Only a world that plays changes the window or the cursor.
    WindowService(const corgi::World& world, newfoundland::Platform& platform, newfoundland::WindowId window,
                  CursorMode cursor);
    ~WindowService() override;

    // In place of a window with a title bar. Logs a message if it is not possible, as in the editor.
    void setFullscreen(bool fullscreen);
    bool isFullscreen() const { return platform_.isFullscreen(window_); }

    // Counts from the next frame. The cursor is always visible while another window has the focus.
    void setCursor(CursorMode mode);
    CursorMode cursor() const { return cursor_; }

    // Once per frame, with real time.
    void update(float seconds);

private:
    newfoundland::Platform& platform_;
    newfoundland::WindowId window_;
    CursorMode cursor_;
    bool plays_;
    bool focused_ = true;
    float idle_ = 0.0f;  // seconds since the mouse was used
    std::optional<bool> visible_{};
};

// Adds the service, and the system that updates it.
void addWindow(corgi::World& world, newfoundland::Platform& platform, newfoundland::WindowId window, CursorMode cursor);

}  // namespace mutt::greyhound
