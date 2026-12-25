# Newfoundland: platform

Newfoundland is the only module that talks to the operating system: windows, input devices, files, clocks, and other programs. The rest of the engine is therefore the same on Windows and Linux.

## What is in it

| Header | Contents |
|---|---|
| `platform.h` | `Platform`, the interface for windows, events, and time. There is one with SDL, and `NullPlatform` for tests, which has no window and whose clock is set by hand |
| `file_system.h` | `FileSystem` reads and writes files. Paths are UTF-8 with forward slashes everywhere |
| `process.h` | Runs other programs, such as the shader compiler |
| `keys.h` | The names of keys and buttons |
| `icon.h`, `thread.h` | Icons of windows, and names of threads |

## How to use it

```cpp
Result<void> addVisit(const newfoundland::FileSystem& files, const std::string& folder) {
    const std::string path = newfoundland::joinPath(folder, "visits.txt");
    MUTT_TRY_ASSIGN(std::string text, files.readText(path));
    text += "one more\n";
    return files.writeAtomic(path, text);  // the file is never half written
}
```

SDL is only used in the source files. Other modules get what they need through the interface.

## More

- [Specification](../../docs/specs/newfoundland.md): all details, and the reasons behind them
