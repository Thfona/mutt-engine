#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <variant>
#include <vector>

#include "mutt/basenji/math.h"
#include "mutt/basenji/result.h"
#include "mutt/newfoundland/file_system.h"
#include "mutt/newfoundland/keys.h"

// The engine's only route to the operating system. See docs/specs/newfoundland.md.

namespace mutt::newfoundland {

// 0 means no window.
enum class WindowId : std::uint32_t { None = 0 };
using GamepadId = std::uint32_t;

struct WindowDesc {
    std::string title = "Mutt";
    int width = 1280;  // window units, which the system scales on high-density screens
    int height = 720;
    bool resizable = true;
    bool fullscreen = false;
    // A PNG. Windows ignores it if the program file has an icon, which has a picture for every size.
    std::span<const std::byte> icon{};
};

struct PixelSize {
    int width = 0;
    int height = 0;
    friend bool operator==(PixelSize, PixelSize) = default;
};

// The user asked to close the window or the program.
struct QuitEvent {};
struct WindowResizedEvent {
    WindowId window;
    PixelSize size;
};
struct WindowFocusEvent {
    bool focused;
};
struct KeyEvent {
    Key key;
    bool down;
    bool repeat = false;
};
// Positions are in pixels from the top left of the window, with Y down.
struct MouseMoveEvent {
    Vec2 position;
    Vec2 delta{};
};
struct MouseButtonEvent {
    MouseButton button;
    bool down;
};
struct MouseWheelEvent {
    // Positive is to the right, and away from the player.
    Vec2 amount;
};
struct GamepadButtonEvent {
    GamepadId gamepad;
    GamepadButton button;
    bool down;
};
struct GamepadAxisEvent {
    GamepadId gamepad;
    GamepadAxis axis;
    float value;
};

// Also sent for each gamepad that is there when the program starts, before its input.
struct GamepadConnectedEvent {
    GamepadId gamepad;
    std::string name{};
};
// Everything held on it counts as released.
struct GamepadDisconnectedEvent {
    GamepadId gamepad;
};

// The answer to openFolderDialog.
struct FolderChosenEvent {
    std::optional<std::string> path;  // empty if the user cancelled
    std::string error{};              // set if the system could not show a dialog
};

// The answer to openFileDialog.
struct FileChosenEvent {
    std::optional<std::string> path;
    std::string error{};
};

// Files or folders from another program, which were dropped on the window together.
struct FilesDroppedEvent {
    std::vector<std::string> paths;
    Vec2 position{};  // in pixels of the window
};

// Text that the user typed, in UTF-8. Only while text input is shown.
struct TextInputEvent {
    std::string text;
};
// Text that an input method is still composing. Empty when it was confirmed, which sends a TextInputEvent as well, or
// given up.
struct TextCompositionEvent {
    std::string text;
    // The caret, or the start of the part that is being chosen, and the length of that part. In characters of the text.
    int start = 0;
    int length = 0;
};

using PlatformEvent = std::variant<QuitEvent, WindowResizedEvent, WindowFocusEvent, KeyEvent, MouseMoveEvent,
                                   MouseButtonEvent, MouseWheelEvent, GamepadButtonEvent, GamepadAxisEvent,
                                   GamepadConnectedEvent, GamepadDisconnectedEvent, FolderChosenEvent, FileChosenEvent,
                                   FilesDroppedEvent, TextInputEvent, TextCompositionEvent>;

class Platform {
public:
    virtual ~Platform() = default;

    virtual Result<WindowId> createWindow(const WindowDesc& desc) = 0;
    virtual void destroyWindow(WindowId window) = 0;
    virtual PixelSize windowSize(WindowId window) const = 0;
    // Fills the screen without a border, or goes back to the size before. The system may take a moment to do it.
    virtual Result<void> setFullscreen(WindowId window, bool fullscreen) = 0;
    // Also true as soon as it was requested, unless the system refuses.
    virtual bool isFullscreen(WindowId window) const = 0;
    virtual bool isMinimized(WindowId window) const = 0;
    // Whether the program can change how its window is shown. A game cannot while it runs in the editor.
    virtual bool ownsWindow() const = 0;
    // Of the mouse, over all windows of the program.
    virtual void setCursorVisible(bool visible) = 0;

    // Collects new events. The result is valid until the next call.
    virtual std::span<const PlatformEvent> pumpEvents() = 0;
    // The events collected by the last call to pumpEvents.
    virtual std::span<const PlatformEvent> events() const = 0;

    // Nanoseconds since an unspecified start. Never goes backwards.
    virtual std::uint64_t ticksNs() const = 0;
    // Returns when ticksNs has reached this time, as exactly as the system allows. Uses the processor for the last part.
    virtual void waitUntil(std::uint64_t ticks) = 0;
    virtual FileSystem& files() = 0;
    // What is printed on a key in the user's keyboard layout, or empty.
    virtual std::string keyLabel(Key key) const = 0;
    // What is printed on a button of the gamepad that was used or connected last, such as "A" or "Cross". Empty if unknown.
    virtual std::string buttonLabel(GamepadButton button) const = 0;
    // The languages of the user, such as "de-DE" or "en", with the best one first. Empty if they are not known.
    virtual std::vector<std::string> preferredLanguages() const = 0;
    // Starts to turn keys into text, for the window that has the focus, and says where that text appears: the line of
    // text in pixels from the top left, and the caret from the left of the line. The window of an input method opens
    // there. Can be called in every frame.
    virtual void showTextInput(const Rect& line, float caret) = 0;
    virtual void hideTextInput() = 0;
    // Whether sounds should be heard. Tests let them advance with their own time instead.
    virtual bool hasSound() const = 0;
    // Shows a message box and waits for it to close.
    virtual void showError(std::string_view title, std::string_view text) = 0;

    // --- For the editor (docs/specs/newfoundland.md §3.1) ---

    virtual void setWindowTitle(WindowId window, const std::string& title) = 0;
    // Empty if there is no text on it.
    virtual std::string clipboardText() = 0;
    virtual Result<void> setClipboardText(const std::string& text) = 0;
    // Returns at once. The answer arrives as a FolderChosenEvent. The folder is where the dialog starts, if possible.
    virtual void openFolderDialog(WindowId window, const std::string& folder) = 0;
    // The same for one file, with a FileChosenEvent. The kind describes the files to choose from, such as "Tiled map",
    // and their extensions have no dot.
    virtual void openFileDialog(WindowId window, const std::string& folder, const std::string& kind,
                                const std::vector<std::string>& extensions) = 0;
    // Opens a file in the program that the system uses for its kind.
    virtual Result<void> openExternally(const std::string& path) = 0;
    // Starts a program with its arguments, and does not wait for it. No shell is involved, so that the name of a file
    // cannot run anything.
    virtual Result<void> runCommand(const std::vector<std::string>& arguments) = 0;
};

// Needs no window, GPU, or display. Tests push events into it and control its clock. Files are real.
class NullPlatform final : public Platform {
public:
    Result<WindowId> createWindow(const WindowDesc& desc) override;
    void destroyWindow(WindowId window) override;
    PixelSize windowSize(WindowId window) const override;
    Result<void> setFullscreen(WindowId window, bool fullscreen) override;
    bool isFullscreen(WindowId window) const override;
    bool isMinimized(WindowId) const override { return false; }
    bool ownsWindow() const override { return true; }
    void setCursorVisible(bool visible) override { cursorVisible_ = visible; }
    bool isCursorVisible() const { return cursorVisible_; }
    std::span<const PlatformEvent> pumpEvents() override;
    std::span<const PlatformEvent> events() const override { return current_; }
    std::uint64_t ticksNs() const override { return ticks_; }
    // Does not wait, but advances the clock.
    void waitUntil(std::uint64_t ticks) override { ticks_ = std::max(ticks_, ticks); }
    FileSystem& files() override { return files_; }
    std::string keyLabel(Key key) const override;
    std::string buttonLabel(GamepadButton button) const override;
    std::vector<std::string> preferredLanguages() const override { return languages_; }
    struct TextInput {
        Rect line;
        float caret = 0.0f;
    };
    void showTextInput(const Rect& line, float caret) override { textInput_ = TextInput{line, caret}; }
    void hideTextInput() override { textInput_.reset(); }
    // Empty while no text is wanted.
    const std::optional<TextInput>& textInput() const { return textInput_; }
    bool hasSound() const override { return false; }
    void showError(std::string_view title, std::string_view text) override;
    void setWindowTitle(WindowId window, const std::string& title) override;
    std::string clipboardText() override { return clipboard_; }
    Result<void> setClipboardText(const std::string& text) override;
    // Both report that there is no dialog, as on a system without one.
    void openFolderDialog(WindowId window, const std::string& folder) override;
    void openFileDialog(WindowId window, const std::string& folder, const std::string& kind,
                        const std::vector<std::string>& extensions) override;
    // Both only remember what they were asked to do.
    Result<void> openExternally(const std::string& path) override;
    Result<void> runCommand(const std::vector<std::string>& arguments) override;
    const std::vector<std::string>& openedFiles() const { return openedFiles_; }
    const std::vector<std::vector<std::string>>& commands() const { return commands_; }

    std::string windowTitle(WindowId window) const;
    void setKeyLabel(Key key, std::string label) { keyLabels_[key] = std::move(label); }
    void setButtonLabel(GamepadButton button, std::string label) { buttonLabels_[button] = std::move(label); }
    void setPreferredLanguages(std::vector<std::string> languages) { languages_ = std::move(languages); }
    // The event is returned by the next call to pumpEvents.
    void push(PlatformEvent event);
    void advance(std::uint64_t nanoseconds) { ticks_ += nanoseconds; }
    const std::vector<std::string>& shownErrors() const { return shownErrors_; }

private:
    FileSystem files_;
    std::unordered_map<WindowId, PixelSize> windows_;
    std::unordered_map<WindowId, bool> fullscreen_;
    bool cursorVisible_ = true;
    std::uint32_t nextWindow_ = 1;
    std::vector<PlatformEvent> queued_;
    std::vector<PlatformEvent> current_;
    std::uint64_t ticks_ = 0;
    std::vector<std::string> shownErrors_;
    std::unordered_map<WindowId, std::string> titles_;
    std::string clipboard_;
    std::vector<std::string> languages_;
    std::optional<TextInput> textInput_;
    std::unordered_map<Key, std::string> keyLabels_;
    std::unordered_map<GamepadButton, std::string> buttonLabels_;
    std::vector<std::string> openedFiles_;
    std::vector<std::vector<std::string>> commands_;
};

Result<std::unique_ptr<Platform>> createSdlPlatform();
std::unique_ptr<NullPlatform> createNullPlatform();

}  // namespace mutt::newfoundland
