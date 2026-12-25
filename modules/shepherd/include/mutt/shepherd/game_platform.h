#pragma once

#include <map>
#include <set>
#include <span>
#include <string>
#include <vector>

#include "mutt/basenji/math.h"
#include "mutt/newfoundland/platform.h"

// The platform as the running game sees it. See docs/specs/shepherd.md §5.

namespace mutt::shepherd {

// Where the window shows the game, in pixels of the window, and how large the game believes its window to be.
struct GameArea {
    Rect shown{};  // from the top left, with Y down
    newfoundland::PixelSize size{1280, 720};
    friend bool operator==(const GameArea&, const GameArea&) = default;
};

// How the Game view chooses the size of the game.
struct GameSize {
    enum class Kind { Panel, Resolution, Shape };
    std::string name;
    Kind kind = Kind::Panel;
    newfoundland::PixelSize size{};  // the resolution, or the sides of the shape
};
// The first fills the panel. The second has the size of the project's window.
std::vector<GameSize> gameSizes(newfoundland::PixelSize projectWindow);
// The largest area in the middle of the panel that has the right shape. The result is relative to the panel.
GameArea fitGame(const GameSize& choice, newfoundland::PixelSize panel);

// Passes everything on, except that the game's window is an area of the editor's, and that the game gets input only
// while it has the focus. The game does not notice when another panel has the focus instead. Keys that are held when the focus goes count as released, and those that are held when it
// returns as pressed.
class GamePlatform final : public newfoundland::Platform {
public:
    // The platform must outlive this one.
    explicit GamePlatform(newfoundland::Platform& platform) : platform_(platform) {}

    void setArea(const GameArea& area) { area_ = area; }
    const GameArea& area() const { return area_; }

    struct Focus {
        bool focused = false;
        // Whether the pointer is over the game, so that a click elsewhere does not reach it.
        bool hovered = false;
        // Whether the next frame of the game reads events. Without this, only what is held at that time counts.
        bool running = true;
    };
    // Takes over the events of the platform's last call to pumpEvents. Once per frame of the editor.
    void route(const Focus& focus);

    std::span<const newfoundland::PlatformEvent> pumpEvents() override;
    std::span<const newfoundland::PlatformEvent> events() const override { return current_; }
    newfoundland::PixelSize windowSize(newfoundland::WindowId) const override { return area_.size; }
    // The window belongs to the editor, which hides the cursor only over the game.
    Result<void> setFullscreen(newfoundland::WindowId, bool fullscreen) override;
    bool isFullscreen(newfoundland::WindowId) const override { return false; }
    bool isMinimized(newfoundland::WindowId window) const override { return platform_.isMinimized(window); }
    bool ownsWindow() const override { return false; }
    void setCursorVisible(bool visible) override { cursorVisible_ = visible; }
    bool isCursorVisible() const { return cursorVisible_; }

    newfoundland::FileSystem& files() override { return platform_.files(); }
    std::string keyLabel(newfoundland::Key key) const override { return platform_.keyLabel(key); }
    std::string buttonLabel(newfoundland::GamepadButton button) const override { return platform_.buttonLabel(button); }
    std::vector<std::string> preferredLanguages() const override { return platform_.preferredLanguages(); }
    void showTextInput(const Rect& line, float caret) override;
    void hideTextInput() override;
    std::uint64_t ticksNs() const override { return platform_.ticksNs(); }
    void waitUntil(std::uint64_t ticks) override { platform_.waitUntil(ticks); }
    bool hasSound() const override { return platform_.hasSound(); }
    void showError(std::string_view title, std::string_view text) override { platform_.showError(title, text); }
    std::string clipboardText() override { return platform_.clipboardText(); }
    Result<void> setClipboardText(const std::string& text) override { return platform_.setClipboardText(text); }

    // The window and its dialogs belong to the editor.
    Result<newfoundland::WindowId> createWindow(const newfoundland::WindowDesc&) override;
    void destroyWindow(newfoundland::WindowId) override {}
    void setWindowTitle(newfoundland::WindowId, const std::string&) override {}
    void openFolderDialog(newfoundland::WindowId, const std::string&) override {}
    void openFileDialog(newfoundland::WindowId, const std::string&, const std::string&,
                        const std::vector<std::string>&) override {}
    Result<void> openExternally(const std::string&) override;
    Result<void> runCommand(const std::vector<std::string>&) override;

private:
    struct Gamepad {
        std::string name;
        std::set<newfoundland::GamepadButton> buttons;
        std::map<newfoundland::GamepadAxis, float> axes;
        friend bool operator==(const Gamepad&, const Gamepad&) = default;
    };
    struct Devices {
        std::set<newfoundland::Key> keys;
        std::set<newfoundland::MouseButton> mouseButtons;
        std::map<newfoundland::GamepadId, Gamepad> gamepads;
        Vec2 pointer;  // in the game's pixels
        bool windowFocused = true;
        // The same with nothing held.
        Devices released() const;
        void apply(const newfoundland::PlatformEvent& event);
    };
    Vec2 toGame(Vec2 window) const;

    newfoundland::Platform& platform_;
    GameArea area_;
    bool focused_ = false;
    bool cursorVisible_ = true;
    bool typing_ = false;
    Devices real_;   // what is held now
    Devices known_;  // what the game believes
    std::vector<newfoundland::PlatformEvent> queued_;
    std::vector<newfoundland::PlatformEvent> current_;
};

}  // namespace mutt::shepherd
