# Newfoundland: Platform

| | |
|---|---|
| Target | `mutt_newfoundland` |
| First needed | M0 |
| Depends on | Basenji, Beagle |
| Third-party | SDL3 (private) |

Newfoundland is the engine's only route to the operating system: windows, device events, files, and clocks. The breed works on land and in water, and this module works on Windows and Linux.

## 1. Interface

```cpp
class Platform {
public:
    virtual Result<WindowId> createWindow(const WindowDesc&) = 0;
    virtual void destroyWindow(WindowId) = 0;
    virtual PixelSize windowSize(WindowId) const = 0;
    virtual std::span<const PlatformEvent> pumpEvents() = 0;  // valid until the next call
    virtual std::span<const PlatformEvent> events() const = 0;  // those of the last call
    virtual uint64_t ticksNs() const = 0;                     // never goes backwards
    virtual FileSystem& files() = 0;
    virtual void showError(std::string_view title, std::string_view text) = 0;
};

Result<std::unique_ptr<Platform>> createSdlPlatform();
std::unique_ptr<NullPlatform> createNullPlatform();
```

Greyhound calls `pumpEvents` once per frame, and other modules read `events`.

`PlatformEvent` is an engine-owned variant covering quit, window resize and focus, key, mouse, wheel, and gamepad events, including the removal of a gamepad. Gamepads are opened when they are connected. Keys are identified by physical position, so WASD stays in the same place on every keyboard layout.

## 2. Null platform

`NullPlatform` needs no window, GPU, or display. Tests push events into it and control its clock. Its files are real. Simulation tests and command-line tools use it.

## 3. Files

`FileSystem` works with real paths. Virtual paths such as `res://` belong to Labrador.

- Paths are UTF-8 with forward slashes on every platform.
- `writeAtomic` writes a temporary file in the same folder, flushes it to disk, then renames it over the target. If the process stops at any point, the old file or the new file is intact. The new file always has a later time than the one that it replaces, also if the clock of the file system has not moved on, because [changed files](labrador.md#41-m1-import-and-reimport) are found by their size and time.
- Windows refuses to open or replace a file for the moment in which another program does so. `read` and `writeAtomic` try again for a fifth of a second, so that the editor, a game, and [`mutt_mcp`](kelpie.md#5-sharing-a-project-with-the-editor) can use one project at once.
- `userDataFolder` returns the platform's folder for the game's saves and logs.

SDL provides both parts: `SDL_FlushIO` flushes to disk, and `SDL_RenamePath` replaces the target.

### 3.1 M1: Editor support

| Function | Purpose |
|---|---|
| `FileSystem::list` | Lists a folder with size and modification time of its files. Labrador uses it to detect changes |
| `FileSystem::copy`, `move`, `removeAll` | Files and folders with everything in them. Copying and moving never replace something |
| `FileSystem::stamp` | Size and modification time of one file |
| `FileSystem::readPart`, `create` | From M2. A part of a file, and a file that is written piece by piece. One that is not finished is removed |
| `FileSystem::makeExecutable` | From M2. Allows running a file on Linux. Does nothing on Windows |
| `ThreadCleanup` | From M2. Threads that use files hold one, so that SDL's memory for the thread is released when it ends |
| `runProgram` | From M2. Runs another program without a window until it ends, and returns its exit code and what it wrote |
| `scaleIcon` | From M2. Makes a square PNG smaller, for the icon of an exported game |
| `FileSystem::lock` | Holds a file until it is released or the program ends, so that a second copy of the editor is noticed |
| `WindowDesc::icon` | Picture of the window. On Windows, an icon in the program file is used instead, because it has every size |
| `setWindowTitle` | Shows the scene and project |
| `openFolderDialog`, and `openFileDialog` from M3 | The system's own dialogs, the second for one file of a certain kind. SDL may answer on another thread, so the result is passed on as a platform event |
| `FilesDroppedEvent` | Files that the user dropped on a window from another program |
| `openExternally` | Opens a file in its default program |
| `runCommand` | Starts a program set in the user's preferences, without a shell, so file names cannot run commands. Windows runs `.cmd` and `.bat` files with its shell regardless, so for these an argument with one of `& \| < > ^ % "` is refused |
| `clipboardText`, `setClipboardText` | System clipboard |

Some Linux systems have no dialog service. If a dialog cannot open, the editor asks for the path in a text field.

### 3.2 M2: Game support

- The name of a gamepad arrives as a platform event when it is connected, and changes of the window focus do as well. The event of a removal only has the number of the gamepad, so Vizsla remembers the name.
- Files can be read from any thread. Everything else in this module stays on the main thread.
- `hasSound` says whether sounds should be heard. It is false for the null platform, so tests are silent and need no device.
- `keyLabel` returns a key's name on the player's own keyboard layout, and `buttonLabel` what is printed on a button of the gamepad that was used or connected last.
- `isMinimized` says whether a window is minimized. Then nothing waits for the display, so [Whippet](whippet.md) limits the frame rate itself.

### 3.3 M3: Window and cursor

- `setFullscreen` fills the display that the window is on, without a change of its resolution. Some systems do it a moment later, so `isFullscreen` returns what was asked for. If the system decides otherwise, SDL reports it, and `isFullscreen` follows.
- `setCursorVisible` counts for all windows of the program.

### 3.4 M3: Languages and text input

- `preferredLanguages` returns the languages of the player from the settings of the system, such as `pt-BR`, with the most preferred first.
- `showTextInput` begins text input, and says where the line and the caret are, so that an input method can put its window there. It is called in every frame while the player types, and `hideTextInput` ends it.
- `TextInputEvent` is text that was typed or confirmed. `TextCompositionEvent` is what an input method is still composing, with the part that is being chosen, in characters. It is empty when composing has ended.
- `NullPlatform` remembers the place of the text, and tests push the events themselves.

### 3.5 M4: Frame rate

- `waitUntil` waits for a time of `ticksNs`. It uses `SDL_DelayPrecise`, which sleeps first and uses the processor for the last part, because systems wake a program up late. `NullPlatform` only advances its clock.
- `ownsWindow` is false for the platform of a game in the editor, whose window belongs to the editor.

## 4. Tests

- Injected events arrive in order through the null platform.
- A gamepad that SDL simulates works when it is present at the start, plugged in later, and plugged in again.
- Killing a process during `writeAtomic` leaves a valid file.
- File names with non-Latin characters work on every platform.
- A review confirms that only Newfoundland, Dalmatian, Basset, and Shepherd link SDL.

## 5. Requirements owned

| Requirement | Where |
|---|---|
| TEC-002 | §1 and [mutt.md §1.3](mutt.md#13-hiding-third-party-libraries) |
