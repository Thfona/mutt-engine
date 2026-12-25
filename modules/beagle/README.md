# Beagle: diagnostics

Beagle is how the engine says what it is doing: messages, statistics, profiling, and lines drawn over the game.

## What is in it

| Header | Contents |
|---|---|
| `log.h` | The macros for messages, and the places where messages go: the console, a file, and memory for tests |
| `statistics.h` | Numbers for each frame, such as draw calls. The panel **Stats** of the editor shows them |
| `profiler.h` | `MUTT_PROFILE_SCOPE`, which measures a block of code. A recording can be opened in Perfetto |
| `debug_draw.h` | Lines, circles, and texts over the game, such as the outlines of colliders |

Release builds leave out debug messages, profiling, and debug drawing.

## How to use it

```cpp
void loadLevel(int number) {
    MUTT_PROFILE_SCOPE("load level");
    MUTT_LOG_INFO("game", "loading level {}", number);
}
```

The first argument of a message is its category, which is the name of the module or of your game. Tests can read what was logged with a `MemorySink`.

## More

- [Specification](../../docs/specs/beagle.md): all details, and the reasons behind them
- [Problems, the log, and the profiler](https://thfona.github.io/mutt-engine/manual/problems/), in the wiki
