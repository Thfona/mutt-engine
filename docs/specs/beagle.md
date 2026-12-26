# Beagle: Diagnostics

| | |
|---|---|
| Target | `mutt_beagle` |
| First needed | M0 |
| Depends on | Basenji |

Beagle is how the engine reports what it is doing: logs, statistics, profiling, and debug drawing.

## 1. Logging

```cpp
MUTT_LOG_WARN("labrador", "missing texture {}", path);
```

| Field | Content |
|---|---|
| Time | Local time with milliseconds |
| Severity | Debug, Info, Warning, Error |
| Category | The module's breed name, or `script` for Lua messages |
| Message | Formatted text |

- Logging is safe from any thread. Messages from one thread keep their order.
- Messages go to a set of sinks. M0 has the console, a file, and an in-memory sink for tests. The editor adds a panel in M1.
- The log file is `user://logs/game.log`. The previous five files are kept. If a second copy of the game starts, the first one goes on writing to its own file, which is then `game.1.log`.
- The first line of the file has the date, because messages only have the time.
- Warnings and errors are flushed to disk at once, so they survive a crash.
- Beagle does not know about virtual paths. The program passes it a real file path at startup, and earlier messages are held in memory until then.

**Repeated messages.** An error raised every frame would flood the log. Callers can pass a repeat key. The first message is written in full, and further ones are counted and summarized once per second: `(repeated 143 times)`. Husky uses this for script errors. `forgetRepeated` starts over, so that [Kelpie](kelpie.md) can report an error in full each time it answers.

## 2. Debug drawing

`DebugDraw` collects lines, circles, and polygons in world coordinates for one frame. Any module can add shapes, and Dalmatian draws them last. Each shape belongs to a channel, such as `physics`, that can be switched on and off while the game runs. In release builds the calls do nothing.

From M2, `text` adds a label. Labels have one size on the screen, whatever the camera shows, and [Dalmatian](dalmatian.md#73-m2-text) draws them above the shapes.

## 3. Later milestones

### 3.1 M1: Statistics

```cpp
MUTT_STAT_COUNT("dalmatian/drawCalls", 1);      // added up within a frame
MUTT_STAT_LEVEL("corgi/objects", count);        // the last value stays
MUTT_STAT_TIME("boxer/step");                   // the time until the end of the block, added up
MUTT_STAT_SECONDS("greyhound/droppedTime", t);  // a time that was measured elsewhere
```

Values are collected per frame, and the last 600 frames are kept. M1 provides frame time, time per frame phase, fixed steps, dropped time, draw calls, sprites, texture pages, objects, components, active bodies, and Lua memory. The calls do nothing in release builds.

While playing, only the running game is counted. The editor's own work appears separately, so it does not distort the game's numbers. Each has a `Statistics` object of its own, and a `StatisticsScope` decides which one the macros count in. Without a scope, and on other threads, they count nothing. The frame time of a game is therefore the time that its own work takes, without waiting for the display. Frames in which the game is suspended are not counted.

`Statistics` takes its clock as an argument, so tests supply the time.

### 3.2 M2: Profiling

`MUTT_PROFILE_SCOPE("name")` measures a block of code. Every frame phase, system, and script callback is measured. Scripts are listed by file and function: callbacks by their name, and other functions, such as event handlers and tasks, by the line where they were written. Systems are listed by the name of their class, without its namespace.

A capture records a chosen number of frames, 120 by default. It is started from Shepherd's Stats panel, or with `whippet --profile <frames> <file>`. The panel shows:

- A bar for each frame, so slow ones stand out
- The nested timings of the selected frame
- Totals by phase, by system, and by script

The time of a frame is the work of the game, without waiting for the display and without the editor. A capture that is started before the game begins with its first frame, and it stays after the game has ended. If the game ends early, the capture has fewer frames.

Captures are saved in the Chrome trace format, which other tools can open. The Stats panel saves them in `.mutt-cache/captures`. When no capture is running, a scope costs one check. Release builds contain no scopes.

### 3.3 M2: Resource report

Lists every loaded asset with its type, memory use, number of references, and what holds them. It also lists assets that failed to load, with the reason. Labrador supplies the data, and Corgi adds the objects. The Stats panel shows the report, and `whippet --resource-report <file>` writes it when the game ends.

Memory is counted in main memory and on the GPU separately. Images in shared textures count for the area they use. The memory of parsed files, such as scenes, is an estimate. Drawn characters share textures between fonts, and are not listed.

- Holders are other assets, and properties of components, such as `Player: SpriteRenderer.sprite`. References that code or a Lua variable keeps are only counted.
- A failed asset stays in the list until it loads or its file is gone, even when nothing needs it anymore. A changed file that does not load is listed too, while its old version is still used.
- The file is JSON with the format `mutt.resources`.
- The report also works in release builds.

## 4. Tests

- Each message has a severity, category, and timestamp, and reaches the file.
- Messages from several threads are complete and never interleaved.
- A repeated message is written once, then summarized.
- In M1: values are added up within a frame, the last 600 frames are kept, and the numbers of the editor and the game do not mix.
- A failed asset load names the asset, the reason, and the requester. This test runs with Labrador.
- In M2: a capture has the asked number of frames, with phases, systems, and the functions of scripts. The resource report names what holds an asset. Terrier tests both with a whole game.

## 5. Requirements owned

| Requirement | Where |
|---|---|
| DBG-001 | §1 |
| DBG-002 | §1 and [mutt.md §5.2](mutt.md#52-errors) |
| DBG-004 | §3.1, shown by Shepherd |
| DBG-005 | §3.2 |
| DBG-006 | §3.3 |
