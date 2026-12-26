# Greyhound: Game Loop

| | |
|---|---|
| Target | `mutt_greyhound` |
| First needed | M0 |
| Depends on | Basenji, Beagle, Newfoundland, Collie, Corgi |

Greyhound runs the laps. It owns the game loop, time, and pausing. Whippet, Shepherd, and the test harness all use this one loop.

## 1. One frame

```cpp
class GameLoop {
public:
    explicit GameLoop(Platform&);
    FrameResult runFrame(World&, double elapsedSeconds);
};
```

The caller supplies the elapsed time, so tests can run exact frames without a real clock. `runFrame` executes the seven steps in [mutt.md §3](mutt.md#3-frame-order). Greyhound pumps the platform events first, and knows only the phases otherwise. Each module adds its own systems to them, so the loop does not depend on physics or rendering.

`FrameResult` says whether the game asked to stop, either through the `Game.quit()` service or because the window was closed. The caller decides what to do: Whippet exits, and Shepherd stops play mode.

## 2. Time

```text
delta        = min(elapsed, 0.25) × timeScale
accumulator += delta
while accumulator ≥ fixedDelta and steps < maxFixedSteps:
    run one fixed step
    accumulator −= fixedDelta
if steps = maxFixedSteps: accumulator = accumulator mod fixedDelta
alpha = accumulator / fixedDelta
```

| Setting | Default |
|---|---|
| `fixedRate` | 60 steps per second |
| `maxFixedSteps` | 8 per frame |
| `timeScale` | 1. Set from Lua, from 0 upwards |

The comparison allows for a rounding error of a billionth of a second, so a frame that lasts exactly one step always runs one.

After a long stall, the game slows down briefly instead of trying to catch up, which could stall it again. Dropped time is counted in the statistics.

Lua uses the `Time` service, listed in [lua-api.md §5](lua-api.md#5-services). `Time.delta` is always the frame's value, so `OnFixedUpdate` should use its `dt` argument.

## 3. Pausing

There are two kinds of pause. Both take effect at the start of the next frame, so a frame is never half paused.

| | Game pause | Editor suspend |
|---|---|---|
| Used for | Pause menus | The editor's pause button |
| Called by | Game code: `Time.setPaused(true)` | Shepherd |
| Fixed updates and physics | Stopped | Stopped |
| `OnUpdate` | Only objects marked `runWhilePaused` | Stopped |
| Rendering | Continues | Continues |

`runWhilePaused` is a GameObject setting, saved in the scene file. Marked objects receive real elapsed time, so a pause menu can animate. Descendants of a marked object are marked too. Creation, destruction, and scene changes still work during a game pause.

Neither pause adds to the accumulator, so resuming causes no jump.

## 4. Performance

The target is 1,000 active bodies and 500 objects with Lua `OnUpdate` at a 99th-percentile frame time under 8.3 ms on the reference machine. The benchmark is in [Terrier](terrier.md).

## 5. Later milestones

- **Editor control (M1).** `suspend`, `resume`, and `step`. A step runs exactly one fixed step followed by one update of the same length, whatever the time scale is, then suspends again. During a game pause, a step only updates the objects marked `runWhilePaused`. While suspended, events are not read, and only the Render phase runs. Systems whose work goes on without frames, such as sound, are told through `System::onSuspended`.
- **Halves of a frame (M1).** `runFrame` is `update` followed by `draw`, which is the Render phase. Shepherd updates the game before it builds its panels and draws it afterwards, together with everything else in the window.

### 5.1 M2: Focus

The world channel receives `FocusChanged { focused }`. By default the game continues.

If the `time` section has `"pauseWhenUnfocused": true`, a game pause starts when focus is lost and ends when it returns. A game that was already paused stays paused. Muting is a separate [audio setting](basset.md#4-pausing).

Held input is released in every case. If the system suspends the computer, the time spent asleep is ignored by the 0.25 second limit in §2.

In Shepherd, moving between the Game view and other panels does not count as losing focus for `FocusChanged` and the pause.

### 5.2 M2: No allocations in a steady frame

Once a scene has settled, a frame makes no heap allocations, apart from those made by Lua. Modules reuse their buffers from frame to frame. Terrier counts allocations with replaced `new` and `delete` operators, together with the allocation hooks of SDL and Box2D.

Two things still allocate now and then: buffers that grow, some of them inside Box2D, and parts of a tilemap that come into view for the first time. A benchmark therefore fails if more than 6 frames per second allocate after the warm-up. Work that allocates in each fixed step would do so 60 times per second. Frames in which the benchmark changes a tile are not counted, because the scene has not settled then, and Box2D allocates every new shape.

### 5.3 M3: Window and cursor

| Lua | Effect |
|---|---|
| `Window.setFullscreen(fullscreen)` | Fills the current display without a border, or goes back to a window of the size before |
| `Window.isFullscreen()` | What was asked for last, unless the system refused |
| `Window.setCursor(mode)` | Shows or hides the mouse cursor from the next frame |
| `Window.cursor()` | The current mode |

| Mode | The cursor is |
|---|---|
| `"visible"` | Always visible |
| `"hidden"` | Always hidden |
| `"autoHide"` | Hidden after 2 seconds without moving the mouse, a click, or the wheel. The time runs on during a pause |

- A game starts with `fullscreen` and `cursor` of its [window settings](mutt.md#61-window-settings). Both stay as they are when the scene changes, and the engine does not save them. A game that offers them as options saves them itself.
- The cursor is visible in every mode while another window has the focus, and when the game ends.
- In the editor, the cursor is hidden only over the Game view, while that has the focus and the game is not suspended. `setFullscreen` writes a warning and changes nothing (DEC-083).
- The engine adds the service `Window` to each world, because it knows the window and the settings. A world in edit mode changes neither the window nor the cursor.

### 5.4 M4: Frame rate

| Lua | Effect |
|---|---|
| `Window.setVsync(on)` | Lets each frame wait for the display, or not |
| `Window.vsync()` | Whether frames really wait. Some systems cannot turn it off, and then it stays `true` |
| `Window.setMaxFps(fps)` | Limits the frames per second, from 1 to 1000. 0 removes the limit |
| `Window.maxFps()` | The limit, or 0 |

- A game starts with `vsync` and `maxFps` of its [window settings](mutt.md#61-window-settings). As with the full screen, both stay as they are when the scene changes, and a game saves them itself.
- With both, the lower rate wins (DEC-089).
- A limit does not change the speed of the game, because each frame gets the time that really passed ([§2](#2-time)).
- `FrameLimiter` waits at the end of a frame, so that the next one starts with fresh input. It plans the end of each frame from the planned end of the one before. Waking up late therefore does not lower the frame rate, and a display with a higher rate still shows the right number of frames. After a frame that took more than a whole one too long, it plans anew instead of hurrying.
- With vertical sync, the display makes frames wait. If ten frames in a row took less than 1 ms, for example because the display is off, each further one waits 5 ms, so that a game does not use all of the computer. A single short frame is normal, because drawing can be ahead of the display.
- Systems wake a program up late. The platform therefore sleeps for most of the time only, and uses the processor for the rest ([newfoundland.md §3.5](newfoundland.md#35-m4-frame-rate)).
- [Whippet](whippet.md) keeps to the limit while a game has a window. Headless runs and games run by assistants ignore it.
- In the editor, both functions write a warning and change nothing, because the editor and the game share a window.
- Only the GPU can switch vertical sync, and this module does not know it. The engine passes two functions to the service.

## 6. Tests

- In M4: frames with different work keep the pace of a limit, long ones do not make others hurry, and late ones do not lower the rate. A game learns when the system refuses to turn vertical sync off.
- In M3: the cursor follows its mode, and comes back without the focus and at the end. The window fills the screen and becomes a window again.
- Recorded phases match the documented order over several frames.
- The number of fixed steps matches elapsed time, and stops at the limit after a stall.
- An object moving by `speed × dt` covers the same distance at 30 and 144 FPS.
- While paused, only marked objects update. Resuming causes no time jump.

## 7. Requirements owned

| Requirement | Where |
|---|---|
| ARC-005 | §1 and [mutt.md §3](mutt.md#3-frame-order) |
| RUN-001 | §1 |
| RUN-002 | §2 |
| RUN-003 | §2 |
| RUN-004 | §1 and [mutt.md §3](mutt.md#3-frame-order) |
| RUN-005 | §3 |
| RUN-006 | §5.1 |
| RUN-008 | §5.3 |
| RUN-009 | §5.3 |
| RUN-010 | §5.4 |
| RUN-011 | §5.4 |
| NFR-004 | §4 |
| NFR-005 | §5.2 |
