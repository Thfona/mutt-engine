#include <SDL3/SDL.h>
#ifdef _WIN32
#include <Windows.h>
#endif

#include <algorithm>
#include <array>
#include <format>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "interop/sdl_interop.h"
#include "mutt/basenji/assert.h"
#include "mutt/beagle/log.h"
#include "mutt/newfoundland/platform.h"

namespace mutt::newfoundland {
namespace {

Key toKey(SDL_Scancode code);

// The opposite of toKey.
SDL_Scancode toScancode(Key key) {
    for (int code = SDL_SCANCODE_UNKNOWN + 1; code < SDL_SCANCODE_COUNT; ++code) {
        if (toKey(static_cast<SDL_Scancode>(code)) == key) {
            return static_cast<SDL_Scancode>(code);
        }
    }
    return SDL_SCANCODE_UNKNOWN;
}

Key toKey(SDL_Scancode code) {
    if (code >= SDL_SCANCODE_A && code <= SDL_SCANCODE_Z) {
        return static_cast<Key>(static_cast<int>(Key::A) + (code - SDL_SCANCODE_A));
    }
    if (code >= SDL_SCANCODE_1 && code <= SDL_SCANCODE_9) {
        return static_cast<Key>(static_cast<int>(Key::Digit1) + (code - SDL_SCANCODE_1));
    }
    if (code >= SDL_SCANCODE_F1 && code <= SDL_SCANCODE_F12) {
        return static_cast<Key>(static_cast<int>(Key::F1) + (code - SDL_SCANCODE_F1));
    }
    switch (code) {
        case SDL_SCANCODE_0: return Key::Digit0;
        case SDL_SCANCODE_SPACE: return Key::Space;
        case SDL_SCANCODE_RETURN: return Key::Enter;
        case SDL_SCANCODE_ESCAPE: return Key::Escape;
        case SDL_SCANCODE_TAB: return Key::Tab;
        case SDL_SCANCODE_BACKSPACE: return Key::Backspace;
        case SDL_SCANCODE_DELETE: return Key::Delete;
        case SDL_SCANCODE_LEFT: return Key::Left;
        case SDL_SCANCODE_RIGHT: return Key::Right;
        case SDL_SCANCODE_UP: return Key::Up;
        case SDL_SCANCODE_DOWN: return Key::Down;
        case SDL_SCANCODE_HOME: return Key::Home;
        case SDL_SCANCODE_END: return Key::End;
        case SDL_SCANCODE_LSHIFT: return Key::LeftShift;
        case SDL_SCANCODE_RSHIFT: return Key::RightShift;
        case SDL_SCANCODE_LCTRL: return Key::LeftCtrl;
        case SDL_SCANCODE_RCTRL: return Key::RightCtrl;
        case SDL_SCANCODE_LALT: return Key::LeftAlt;
        case SDL_SCANCODE_RALT: return Key::RightAlt;
        case SDL_SCANCODE_COMMA: return Key::Comma;
        case SDL_SCANCODE_PERIOD: return Key::Period;
        case SDL_SCANCODE_SLASH: return Key::Slash;
        case SDL_SCANCODE_SEMICOLON: return Key::Semicolon;
        case SDL_SCANCODE_APOSTROPHE: return Key::Apostrophe;
        case SDL_SCANCODE_LEFTBRACKET: return Key::LeftBracket;
        case SDL_SCANCODE_RIGHTBRACKET: return Key::RightBracket;
        case SDL_SCANCODE_BACKSLASH: return Key::Backslash;
        case SDL_SCANCODE_MINUS: return Key::Minus;
        case SDL_SCANCODE_EQUALS: return Key::Equals;
        case SDL_SCANCODE_GRAVE: return Key::Grave;
        case SDL_SCANCODE_INSERT: return Key::Insert;
        case SDL_SCANCODE_PAGEUP: return Key::PageUp;
        case SDL_SCANCODE_PAGEDOWN: return Key::PageDown;
        case SDL_SCANCODE_CAPSLOCK: return Key::CapsLock;
        case SDL_SCANCODE_NUMLOCKCLEAR: return Key::NumLock;
        case SDL_SCANCODE_SCROLLLOCK: return Key::ScrollLock;
        case SDL_SCANCODE_PRINTSCREEN: return Key::PrintScreen;
        case SDL_SCANCODE_PAUSE: return Key::Pause;
        case SDL_SCANCODE_APPLICATION: return Key::Menu;
        case SDL_SCANCODE_NONUSBACKSLASH: return Key::IntlBackslash;
        case SDL_SCANCODE_INTERNATIONAL1: return Key::IntlRo;
        case SDL_SCANCODE_KP_0: return Key::Numpad0;
        case SDL_SCANCODE_KP_1: return Key::Numpad1;
        case SDL_SCANCODE_KP_2: return Key::Numpad2;
        case SDL_SCANCODE_KP_3: return Key::Numpad3;
        case SDL_SCANCODE_KP_4: return Key::Numpad4;
        case SDL_SCANCODE_KP_5: return Key::Numpad5;
        case SDL_SCANCODE_KP_6: return Key::Numpad6;
        case SDL_SCANCODE_KP_7: return Key::Numpad7;
        case SDL_SCANCODE_KP_8: return Key::Numpad8;
        case SDL_SCANCODE_KP_9: return Key::Numpad9;
        case SDL_SCANCODE_KP_PERIOD: return Key::NumpadPeriod;
        case SDL_SCANCODE_KP_COMMA: return Key::NumpadComma;
        case SDL_SCANCODE_KP_DIVIDE: return Key::NumpadDivide;
        case SDL_SCANCODE_KP_MULTIPLY: return Key::NumpadMultiply;
        case SDL_SCANCODE_KP_MINUS: return Key::NumpadMinus;
        case SDL_SCANCODE_KP_PLUS: return Key::NumpadPlus;
        case SDL_SCANCODE_KP_EQUALS: return Key::NumpadEquals;
        case SDL_SCANCODE_KP_ENTER: return Key::NumpadEnter;
        default: return Key::Unknown;
    }
}

std::optional<GamepadButton> toButton(Uint8 button) {
    switch (button) {
        case SDL_GAMEPAD_BUTTON_SOUTH: return GamepadButton::South;
        case SDL_GAMEPAD_BUTTON_EAST: return GamepadButton::East;
        case SDL_GAMEPAD_BUTTON_WEST: return GamepadButton::West;
        case SDL_GAMEPAD_BUTTON_NORTH: return GamepadButton::North;
        case SDL_GAMEPAD_BUTTON_START: return GamepadButton::Start;
        case SDL_GAMEPAD_BUTTON_BACK: return GamepadButton::Back;
        case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: return GamepadButton::LeftShoulder;
        case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return GamepadButton::RightShoulder;
        case SDL_GAMEPAD_BUTTON_LEFT_STICK: return GamepadButton::LeftStickPress;
        case SDL_GAMEPAD_BUTTON_RIGHT_STICK: return GamepadButton::RightStickPress;
        case SDL_GAMEPAD_BUTTON_DPAD_UP: return GamepadButton::DPadUp;
        case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return GamepadButton::DPadDown;
        case SDL_GAMEPAD_BUTTON_DPAD_LEFT: return GamepadButton::DPadLeft;
        case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: return GamepadButton::DPadRight;
        default: return std::nullopt;
    }
}

std::optional<GamepadAxis> toAxis(Uint8 axis) {
    switch (axis) {
        case SDL_GAMEPAD_AXIS_LEFTX: return GamepadAxis::LeftStickX;
        case SDL_GAMEPAD_AXIS_LEFTY: return GamepadAxis::LeftStickY;
        case SDL_GAMEPAD_AXIS_RIGHTX: return GamepadAxis::RightStickX;
        case SDL_GAMEPAD_AXIS_RIGHTY: return GamepadAxis::RightStickY;
        case SDL_GAMEPAD_AXIS_LEFT_TRIGGER: return GamepadAxis::LeftTrigger;
        case SDL_GAMEPAD_AXIS_RIGHT_TRIGGER: return GamepadAxis::RightTrigger;
        default: return std::nullopt;
    }
}

SDL_GamepadButton fromButton(GamepadButton button) {
    for (int candidate = 0; candidate < SDL_GAMEPAD_BUTTON_COUNT; ++candidate) {
        if (toButton(static_cast<Uint8>(candidate)) == button) {
            return static_cast<SDL_GamepadButton>(candidate);
        }
    }
    return SDL_GAMEPAD_BUTTON_INVALID;
}

// SDL may answer a dialog on another thread, or after the platform is gone.
struct DialogAnswers {
    std::mutex mutex;
    std::vector<PlatformEvent> events;
};

// What SDL needs until the dialog is answered.
struct DialogRequest {
    std::shared_ptr<DialogAnswers> answers;
    std::string kind{};
    std::string pattern{};
    SDL_DialogFileFilter filter{};
};

template <class Event>
void SDLCALL onChosen(void* user, const char* const* files, int) {
    const std::unique_ptr<DialogRequest> request(static_cast<DialogRequest*>(user));
    Event event;
    if (!files) {
        event.error = SDL_GetError();
    } else if (*files) {
        event.path = *files;
#ifdef _WIN32
        // Elsewhere, it is a part of a name.
        std::ranges::replace(*event.path, '\\', '/');
#endif
    }
    const std::lock_guard lock(request->answers->mutex);
    request->answers->events.push_back(std::move(event));
}

// Whether the program file has an icon, which SDL gives to every window.
bool programHasIcon() {
#ifdef _WIN32
    bool found = false;
    EnumResourceNamesW(
        nullptr, MAKEINTRESOURCEW(14),  // RT_GROUP_ICON
        [](HMODULE, LPCWSTR, LPWSTR, LONG_PTR result) -> BOOL {
            *reinterpret_cast<bool*>(result) = true;
            return FALSE;
        },
        reinterpret_cast<LONG_PTR>(&found));
    return found;
#else
    return false;
#endif
}

// A window without its icon is still useful, so problems are only logged.
void setIcon(SDL_Window* window, std::span<const std::byte> png) {
    if (programHasIcon()) {
        return;
    }
    SDL_Surface* image = SDL_LoadPNG_IO(SDL_IOFromConstMem(png.data(), png.size()), true);
    if (!image || !SDL_SetWindowIcon(window, image)) {
        MUTT_LOG_WARN("newfoundland", "the window has no icon: {}", SDL_GetError());
    }
    SDL_DestroySurface(image);
}

// The file of a program that is given by its name only. SDL would find programs that end in .exe, but many others are
// scripts, such as code.cmd.
std::string findProgram(const std::string& name) {
#ifdef _WIN32
    if (name.find_first_of("/\\") != std::string::npos) {
        return name;
    }
    const char* variable = SDL_getenv("PATH");
    std::string_view folders = variable ? variable : "";
    while (!folders.empty()) {
        const std::string_view folder = folders.substr(0, folders.find(';'));
        folders.remove_prefix(std::min(folder.size() + 1, folders.size()));
        for (const char* extension : {"", ".exe", ".cmd", ".bat"}) {
            const std::string path = joinPath(folder, name + extension);
            const bool complete = *extension || name.find('.') != std::string::npos;
            SDL_PathInfo info;
            if (!folder.empty() && complete && SDL_GetPathInfo(path.c_str(), &info) && info.type == SDL_PATHTYPE_FILE) {
                return path;
            }
        }
    }
#endif
    return name;
}

// Windows runs these files with its shell.
bool isShellScript([[maybe_unused]] const std::string& program) {
#ifdef _WIN32
    std::string end = program.substr(program.size() - std::min<std::size_t>(program.size(), 4));
    std::ranges::transform(end, end.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; });
    return end == ".cmd" || end == ".bat";
#else
    return false;
#endif
}

// The command line for such a script. SDL would escape the spaces in its path, and then not find it. A script usually
// hands its arguments on to another program, and the shell reads them again without any protection. The name of a file
// could then run a command, so special characters are refused.
Result<std::string> shellCommandLine(const std::string& program, const std::vector<std::string>& arguments) {
    std::string line = '"' + program + '"';
    std::ranges::replace(line, '/', '\\');
    for (std::size_t i = 1; i < arguments.size(); ++i) {
        if (arguments[i].find_first_of("&|<>^%\"\r\n") != std::string::npos) {
            return Error(ErrorCode::InvalidArgument,
                         program + " is a script of the Windows shell, which could run a part of this as a command: " +
                             arguments[i]);
        }
        // A backslash before a quotation mark would take away its meaning.
        line += " \"" + arguments[i] + (arguments[i].ends_with('\\') ? "\\\"" : "\"");
    }
    return line;
}

// What SDL_OpenURL needs to open a file.
std::string fileUrl(const std::string& path) {
#ifdef _WIN32
    // Windows opens paths as well, and would misread other than English letters in a URL.
    std::string native = path;
    std::ranges::replace(native, '/', '\\');
    return native;
#else
    constexpr std::string_view safe =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-._~/";
    std::string url = "file://";
    for (const char c : path) {
        url += safe.find(c) != std::string_view::npos ? std::string(1, c)
                                                      : std::format("%{:02X}", static_cast<unsigned char>(c));
    }
    return url;
#endif
}

class SdlPlatform final : public Platform {
public:
    ~SdlPlatform() override {
        for (const auto& [id, gamepad] : gamepads_) {
            SDL_CloseGamepad(gamepad);
        }
        for (const auto& [id, window] : windows_) {
            SDL_DestroyWindow(window);
        }
        SDL_Quit();
    }

    Result<void> start() {
        if (!SDL_Init(SDL_INIT_VIDEO)) {
            return Error(ErrorCode::Unavailable, std::string("no usable display: ") + SDL_GetError());
        }
        // A game is still playable without gamepad support.
        if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) {
            MUTT_LOG_WARN("newfoundland", "gamepads are not available: {}", SDL_GetError());
            return {};
        }
        // Gamepads that are already there are opened in the first call to pumpEvents, because SDL reports them as added.
        return {};
    }

    Result<WindowId> createWindow(const WindowDesc& desc) override {
        MUTT_ASSERT_MAIN_THREAD();
        SDL_WindowFlags flags = SDL_WINDOW_HIGH_PIXEL_DENSITY;
        if (desc.resizable) {
            flags |= SDL_WINDOW_RESIZABLE;
        }
        if (desc.fullscreen) {
            flags |= SDL_WINDOW_FULLSCREEN;
        }
        SDL_Window* window = SDL_CreateWindow(desc.title.c_str(), desc.width, desc.height, flags);
        if (!window) {
            return Error(ErrorCode::Unavailable, std::string("could not create a window: ") + SDL_GetError());
        }
        const auto id = static_cast<WindowId>(SDL_GetWindowID(window));
        windows_[id] = window;
        setKnownFullscreen(id, desc.fullscreen);
        if (!desc.icon.empty()) {
            setIcon(window, desc.icon);
        }
        return id;
    }

    void destroyWindow(WindowId window) override {
        if (SDL_Window* found = find(window)) {
            if (typingIn_ == found) {
                hideTextInput();
            }
            SDL_DestroyWindow(found);
            windows_.erase(window);
            fullscreen_.erase(window);
        }
    }

    bool isMinimized(WindowId window) const override {
        SDL_Window* found = find(window);
        return found && (SDL_GetWindowFlags(found) & SDL_WINDOW_MINIMIZED) != 0;
    }
    bool ownsWindow() const override { return true; }

    Result<void> setFullscreen(WindowId window, bool fullscreen) override {
        MUTT_ASSERT_MAIN_THREAD();
        SDL_Window* found = find(window);
        if (!found) {
            return Error(ErrorCode::NotFound, "there is no window");
        }
        if (!SDL_SetWindowFullscreen(found, fullscreen)) {
            return Error(ErrorCode::Unavailable, SDL_GetError());
        }
        // Some systems do it later, and an event tells if they refuse.
        setKnownFullscreen(window, fullscreen);
        return {};
    }
    bool isFullscreen(WindowId window) const override { return fullscreen_.contains(window); }

    void setCursorVisible(bool visible) override {
        MUTT_ASSERT_MAIN_THREAD();
        if (!(visible ? SDL_ShowCursor() : SDL_HideCursor())) {
            MUTT_LOG_WARN("newfoundland", "the cursor was not changed: {}", SDL_GetError());
        }
    }

    PixelSize windowSize(WindowId window) const override {
        PixelSize size;
        if (SDL_Window* found = find(window)) {
            SDL_GetWindowSizeInPixels(found, &size.width, &size.height);
        }
        return size;
    }

    std::span<const PlatformEvent> pumpEvents() override {
        MUTT_ASSERT_MAIN_THREAD();
        events_.clear();
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (hook_) {
                hook_(event);
            }
            translate(event);
        }
        const std::lock_guard lock(answers_->mutex);
        for (PlatformEvent& answer : answers_->events) {
            events_.push_back(std::move(answer));
        }
        answers_->events.clear();
        return events_;
    }

    std::span<const PlatformEvent> events() const override { return events_; }
    std::uint64_t ticksNs() const override { return SDL_GetTicksNS(); }
    void waitUntil(std::uint64_t ticks) override {
        if (const std::uint64_t now = ticksNs(); now < ticks) {
            SDL_DelayPrecise(ticks - now);
        }
    }
    FileSystem& files() override { return files_; }

    std::vector<std::string> preferredLanguages() const override {
        std::vector<std::string> languages;
        int count = 0;
        SDL_Locale** locales = SDL_GetPreferredLocales(&count);
        for (int i = 0; locales && i < count; ++i) {
            languages.emplace_back(locales[i]->language);
            if (locales[i]->country) {
                languages.back() += std::string("-") + locales[i]->country;
            }
        }
        SDL_free(locales);
        return languages;
    }

    void showTextInput(const Rect& line, float caret) override {
        MUTT_ASSERT_MAIN_THREAD();
        SDL_Window* window = SDL_GetKeyboardFocus();
        if (!window) {
            return;
        }
        if (typingIn_ != window && typingIn_) {
            hideTextInput();
        }
        typingIn_ = window;
        // The editor may have ended it for a field of its own.
        if (!SDL_TextInputActive(window)) {
            shownLine_.reset();
            if (!SDL_StartTextInput(window)) {
                beagle::logger().writeRepeating("newfoundland.text", beagle::Severity::Error, "newfoundland",
                                                std::string("text cannot be typed: ") + SDL_GetError());
                return;
            }
        }
        const float scale = 1.0f / density(SDL_GetWindowID(window));
        const SDL_Rect area{static_cast<int>(line.x * scale), static_cast<int>(line.y * scale),
                            std::max(1, static_cast<int>(line.width * scale)),
                            std::max(1, static_cast<int>(line.height * scale))};
        const auto shown = std::array{area.x, area.y, area.w, area.h, static_cast<int>(caret * scale)};
        if (shown != shownLine_) {
            shownLine_ = shown;
            SDL_SetTextInputArea(window, &area, shown[4]);
        }
    }

    void hideTextInput() override {
        if (typingIn_ && SDL_TextInputActive(typingIn_)) {
            SDL_StopTextInput(typingIn_);
        }
        typingIn_ = nullptr;
        shownLine_.reset();
    }

    bool hasSound() const override { return true; }
    void showError(std::string_view title, std::string_view text) override {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, std::string(title).c_str(), std::string(text).c_str(), nullptr);
    }

    void setWindowTitle(WindowId window, const std::string& title) override {
        if (SDL_Window* found = find(window)) {
            SDL_SetWindowTitle(found, title.c_str());
        }
    }

    std::string clipboardText() override {
        char* text = SDL_GetClipboardText();
        std::string result = text ? text : "";
        SDL_free(text);
        return result;
    }

    Result<void> setClipboardText(const std::string& text) override {
        if (!SDL_SetClipboardText(text.c_str())) {
            return Error(ErrorCode::Unavailable, std::string("could not use the clipboard: ") + SDL_GetError());
        }
        return {};
    }

    void openFolderDialog(WindowId window, const std::string& folder) override {
        MUTT_ASSERT_MAIN_THREAD();
        SDL_ShowOpenFolderDialog(onChosen<FolderChosenEvent>, new DialogRequest{answers_}, find(window),
                                 folder.empty() ? nullptr : folder.c_str(), false);
    }
    void openFileDialog(WindowId window, const std::string& folder, const std::string& kind,
                        const std::vector<std::string>& extensions) override {
        MUTT_ASSERT_MAIN_THREAD();
        auto* request = new DialogRequest{answers_, kind};
        for (const std::string& extension : extensions) {
            request->pattern += (request->pattern.empty() ? "" : ";") + extension;
        }
        request->filter = {request->kind.c_str(), request->pattern.c_str()};
        // SDL wants a slash at the end if the place is a folder.
        const std::string place = folder.empty() || folder.ends_with('/') ? folder : folder + "/";
        SDL_ShowOpenFileDialog(onChosen<FileChosenEvent>, request, find(window), &request->filter, 1,
                               place.empty() ? nullptr : place.c_str(), false);
    }

    std::string keyLabel(Key key) const override {
        const SDL_Scancode code = toScancode(key);
        if (code == SDL_SCANCODE_UNKNOWN) {
            return {};
        }
        // The third argument asks for the key as it is typed, and not as events name it.
        const char* name = SDL_GetKeyName(SDL_GetKeyFromScancode(code, SDL_KMOD_NONE, false));
        return name ? name : "";
    }

    std::string buttonLabel(GamepadButton button) const override {
        SDL_Gamepad* gamepad = usedGamepad_ != 0 ? SDL_GetGamepadFromID(usedGamepad_) : nullptr;
        if (!gamepad) {
            return {};
        }
        switch (SDL_GetGamepadButtonLabel(gamepad, fromButton(button))) {
            case SDL_GAMEPAD_BUTTON_LABEL_A: return "A";
            case SDL_GAMEPAD_BUTTON_LABEL_B: return "B";
            case SDL_GAMEPAD_BUTTON_LABEL_X: return "X";
            case SDL_GAMEPAD_BUTTON_LABEL_Y: return "Y";
            case SDL_GAMEPAD_BUTTON_LABEL_CROSS: return "Cross";
            case SDL_GAMEPAD_BUTTON_LABEL_CIRCLE: return "Circle";
            case SDL_GAMEPAD_BUTTON_LABEL_SQUARE: return "Square";
            case SDL_GAMEPAD_BUTTON_LABEL_TRIANGLE: return "Triangle";
            default: return {};
        }
    }

    Result<void> openExternally(const std::string& path) override {
        if (!SDL_OpenURL(fileUrl(path).c_str())) {
            return Error(ErrorCode::Unavailable, "no program could open " + path + ": " + SDL_GetError());
        }
        return {};
    }

    Result<void> runCommand(const std::vector<std::string>& arguments) override {
        if (arguments.empty()) {
            return Error(ErrorCode::InvalidArgument, "the command is empty");
        }
        const std::string program = findProgram(arguments.front());
        std::string line;
        if (isShellScript(program)) {
            MUTT_TRY_ASSIGN(line, shellCommandLine(program, arguments));
        }
        std::vector<const char*> pointers{program.c_str()};
        for (std::size_t i = 1; i < arguments.size(); ++i) {
            pointers.push_back(arguments[i].c_str());
        }
        pointers.push_back(nullptr);
        const SDL_PropertiesID properties = SDL_CreateProperties();
        SDL_SetPointerProperty(properties, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, pointers.data());
        if (!line.empty()) {
            SDL_SetStringProperty(properties, SDL_PROP_PROCESS_CREATE_CMDLINE_STRING, line.c_str());
        }
        // It goes on when this program ends.
        SDL_SetBooleanProperty(properties, SDL_PROP_PROCESS_CREATE_BACKGROUND_BOOLEAN, true);
        SDL_Process* process = SDL_CreateProcessWithProperties(properties);
        const std::string problem = process ? "" : SDL_GetError();
        SDL_DestroyProperties(properties);
        SDL_DestroyProcess(process);  // only what is known about it here
        if (!process) {
            return Error(ErrorCode::Unavailable, "could not start " + arguments.front() + ": " + problem);
        }
        return {};
    }

    void setEventHook(std::function<void(const SDL_Event&)> hook) { hook_ = std::move(hook); }

    SDL_Window* find(WindowId window) const {
        const auto it = windows_.find(window);
        return it != windows_.end() ? it->second : nullptr;
    }

private:
    void setKnownFullscreen(WindowId window, bool fullscreen) {
        if (fullscreen) {
            fullscreen_.insert(window);
        } else {
            fullscreen_.erase(window);
        }
    }

    // SDL reports the pointer in window units, but the engine uses pixels.
    float density(SDL_WindowID window) const {
        SDL_Window* found = find(static_cast<WindowId>(window));
        const float value = found ? SDL_GetWindowPixelDensity(found) : 1.0f;
        return value > 0.0f ? value : 1.0f;
    }

    static const char* nameOf(SDL_Gamepad* gamepad) {
        const char* name = SDL_GetGamepadName(gamepad);
        return name ? name : "Unknown gamepad";
    }

    void openGamepad(SDL_JoystickID id) {
        if (gamepads_.contains(id)) {
            return;
        }
        if (SDL_Gamepad* gamepad = SDL_OpenGamepad(id)) {
            gamepads_.emplace(id, gamepad);
            usedGamepad_ = id;
            events_.push_back(GamepadConnectedEvent{id, nameOf(gamepad)});
            MUTT_LOG_INFO("newfoundland", "using gamepad {}", nameOf(gamepad));
        } else {
            MUTT_LOG_WARN("newfoundland", "a gamepad could not be opened: {}", SDL_GetError());
        }
    }

    void translate(const SDL_Event& event) {
        switch (event.type) {
            case SDL_EVENT_QUIT:
            case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
                events_.push_back(QuitEvent{});
                break;
            case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
                events_.push_back(WindowResizedEvent{static_cast<WindowId>(event.window.windowID),
                                                     {event.window.data1, event.window.data2}});
                break;
            case SDL_EVENT_WINDOW_ENTER_FULLSCREEN:
            case SDL_EVENT_WINDOW_LEAVE_FULLSCREEN:
                setKnownFullscreen(static_cast<WindowId>(event.window.windowID),
                                   event.type == SDL_EVENT_WINDOW_ENTER_FULLSCREEN);
                break;
            case SDL_EVENT_WINDOW_FOCUS_GAINED:
            case SDL_EVENT_WINDOW_FOCUS_LOST:
                events_.push_back(WindowFocusEvent{event.type == SDL_EVENT_WINDOW_FOCUS_GAINED});
                break;
            case SDL_EVENT_KEY_DOWN:
            case SDL_EVENT_KEY_UP:
                if (const Key key = toKey(event.key.scancode); key != Key::Unknown) {
                    events_.push_back(KeyEvent{key, event.key.down, event.key.repeat});
                }
                break;
            case SDL_EVENT_TEXT_INPUT:
                events_.push_back(TextInputEvent{event.text.text ? event.text.text : ""});
                break;
            case SDL_EVENT_TEXT_EDITING:
                events_.push_back(TextCompositionEvent{event.edit.text ? event.edit.text : "",
                                                       std::max(event.edit.start, 0), std::max(event.edit.length, 0)});
                break;
            case SDL_EVENT_MOUSE_MOTION: {
                const float scale = density(event.motion.windowID);
                events_.push_back(MouseMoveEvent{Vec2{event.motion.x, event.motion.y} * scale,
                                                 Vec2{event.motion.xrel, event.motion.yrel} * scale});
                break;
            }
            case SDL_EVENT_MOUSE_BUTTON_DOWN:
            case SDL_EVENT_MOUSE_BUTTON_UP:
                switch (event.button.button) {
                    case SDL_BUTTON_LEFT:
                        events_.push_back(MouseButtonEvent{MouseButton::Left, event.button.down});
                        break;
                    case SDL_BUTTON_MIDDLE:
                        events_.push_back(MouseButtonEvent{MouseButton::Middle, event.button.down});
                        break;
                    case SDL_BUTTON_RIGHT:
                        events_.push_back(MouseButtonEvent{MouseButton::Right, event.button.down});
                        break;
                    case SDL_BUTTON_X1:
                        events_.push_back(MouseButtonEvent{MouseButton::Back, event.button.down});
                        break;
                    case SDL_BUTTON_X2:
                        events_.push_back(MouseButtonEvent{MouseButton::Forward, event.button.down});
                        break;
                    default: break;
                }
                break;
            case SDL_EVENT_MOUSE_WHEEL: {
                const float sign = event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1.0f : 1.0f;
                events_.push_back(MouseWheelEvent{Vec2{event.wheel.x, event.wheel.y} * sign});
                break;
            }
            case SDL_EVENT_DROP_FILE:
                if (event.drop.data) {
                    dropped_.emplace_back(event.drop.data);
#ifdef _WIN32
                    std::ranges::replace(dropped_.back(), '\\', '/');
#endif
                }
                break;
            case SDL_EVENT_DROP_COMPLETE:
                if (!dropped_.empty()) {
                    events_.push_back(FilesDroppedEvent{std::exchange(dropped_, {}),
                                                        Vec2{event.drop.x, event.drop.y} *
                                                            density(event.drop.windowID)});
                }
                break;
            case SDL_EVENT_GAMEPAD_ADDED: openGamepad(event.gdevice.which); break;
            case SDL_EVENT_GAMEPAD_REMOVED:
                if (const auto it = gamepads_.find(event.gdevice.which); it != gamepads_.end()) {
                    MUTT_LOG_INFO("newfoundland", "gamepad {} was disconnected", nameOf(it->second));
                    SDL_CloseGamepad(it->second);
                    gamepads_.erase(it);
                    if (usedGamepad_ == event.gdevice.which) {
                        usedGamepad_ = gamepads_.empty() ? 0 : gamepads_.begin()->first;
                    }
                    events_.push_back(GamepadDisconnectedEvent{event.gdevice.which});
                }
                break;
            case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
            case SDL_EVENT_GAMEPAD_BUTTON_UP:
                if (const auto button = toButton(event.gbutton.button)) {
                    usedGamepad_ = event.gbutton.which;
                    events_.push_back(GamepadButtonEvent{event.gbutton.which, *button, event.gbutton.down});
                }
                break;
            case SDL_EVENT_GAMEPAD_AXIS_MOTION:
                if (const auto axis = toAxis(event.gaxis.axis)) {
                    float value = std::max(static_cast<float>(event.gaxis.value) / 32767.0f, -1.0f);
                    // SDL has Y pointing down on sticks, and the engine has it pointing up.
                    if (*axis == GamepadAxis::LeftStickY || *axis == GamepadAxis::RightStickY) {
                        value = -value;
                    }
                    if (std::abs(value) > 0.5f) {  // sticks are never quite still
                        usedGamepad_ = event.gaxis.which;
                    }
                    events_.push_back(GamepadAxisEvent{event.gaxis.which, *axis, value});
                }
                break;
            default: break;
        }
    }

    FileSystem files_;
    std::unordered_map<WindowId, SDL_Window*> windows_;
    std::unordered_set<WindowId> fullscreen_;
    std::unordered_map<SDL_JoystickID, SDL_Gamepad*> gamepads_;
    SDL_JoystickID usedGamepad_ = 0;  // by the player, or connected last
    std::vector<PlatformEvent> events_;
    SDL_Window* typingIn_ = nullptr;
    std::optional<std::array<int, 5>> shownLine_{};
    std::vector<std::string> dropped_;  // files that arrive one by one
    std::function<void(const SDL_Event&)> hook_;
    std::shared_ptr<DialogAnswers> answers_ = std::make_shared<DialogAnswers>();
};

}  // namespace

Result<std::unique_ptr<Platform>> createSdlPlatform() {
    auto platform = std::make_unique<SdlPlatform>();
    MUTT_TRY(platform->start());
    return std::unique_ptr<Platform>(std::move(platform));
}

SDL_Window* interop::sdlWindow(Platform& platform, WindowId window) {
    auto* sdl = dynamic_cast<SdlPlatform*>(&platform);
    return sdl ? sdl->find(window) : nullptr;
}

void interop::setEventHook(Platform& platform, std::function<void(const SDL_Event&)> hook) {
    if (auto* sdl = dynamic_cast<SdlPlatform*>(&platform)) {
        sdl->setEventHook(std::move(hook));
    }
}

}  // namespace mutt::newfoundland
