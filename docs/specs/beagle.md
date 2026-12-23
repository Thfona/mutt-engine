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
- The log file is `user://logs/game.log`. The previous five files are kept.
- Errors are flushed to disk at once, so they survive a crash.
- Beagle does not know about virtual paths. The program passes it a real file path at startup, and earlier messages are held in memory until then.

**Repeated messages.** An error raised every frame would flood the log. Callers can pass a repeat key. The first message is written in full, and further ones are counted and summarized once per second: `(repeated 143 times)`. Husky uses this for script errors.

## 2. Debug drawing

`DebugDraw` collects lines, circles, and polygons in world coordinates for one frame. Any module can add shapes, and Dalmatian draws them last. Each shape belongs to a channel, such as `physics`, that can be switched on and off while the game runs. In release builds the calls do nothing.

Text labels are not available until M2, when text rendering arrives.

## 3. Later milestones

- **Statistics (M1).** Named counters and timers, such as frame time, draw calls, and object count. Modules write them, and Shepherd shows them.
- **Profiling (M2).** `MUTT_PROFILE_SCOPE("name")` records nested timings. A capture covers a chosen number of frames, with time per phase and per script.
- **Resource report (M2).** Lists loaded resources with memory use and reference counts, using data from Labrador.

## 4. Tests

- Each message has a severity, category, and timestamp, and reaches the file.
- Messages from several threads are complete and never interleaved.
- A repeated message is written once, then summarized.
- A failed asset load names the asset, the reason, and the requester. This test runs with Labrador.

## 5. Requirements owned

| Requirement | Where |
|---|---|
| DBG-001 | §1 |
| DBG-002 | §1 and [mutt.md §5.2](mutt.md#52-errors) |
| DBG-004 | §3, shown by Shepherd |
| DBG-005 | §3 |
| DBG-006 | §3 |
