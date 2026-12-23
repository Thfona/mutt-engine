# Poodle: Animation

| | |
|---|---|
| Target | `mutt_poodle` |
| First needed | M0 |
| Depends on | Basenji, Beagle, Collie, Labrador, Corgi, Dalmatian |

Poodle strikes the poses: it plays frame-based sprite animations.

## 1. Clips

```json
{
  "format": "mutt.anim",
  "version": 1,
  "texture": { "path": "res://hero.png" },
  "loop": true,
  "frames": [
    { "region": [0, 0, 32, 32], "duration": 0.1 },
    { "region": [32, 0, 32, 32], "duration": 0.25 }
  ]
}
```

Durations are in seconds and must be greater than zero. A clip needs at least one frame.

## 2. Playing clips

The `Animator` component controls the `SpriteRenderer` on the same object. Without one, it logs a warning and does nothing.

| Property | Default | Meaning |
|---|---|---|
| `clip` | None | Current clip |
| `playOnStart` | `true` | Start automatically |
| `speed` | `1` | 0 freezes, and negative values are rejected |
| `loop` | From the clip | Can be overridden |

| Lua | Effect |
|---|---|
| `animator:play(clip)` | Starts a clip. Playing the current clip again does not restart it |
| `animator:restart()` | Returns to the first frame |
| `animator:stop()` | Stops on the current frame |
| `animator:isPlaying()` | False once a clip without looping has ended |

Animation advances in step 5, after `OnUpdate`, so a clip started in a script appears in the same frame. It uses game time and stops when the game is paused, unless the object is marked `runWhilePaused`.

Time carries over between frames. After a slow frame, the clip moves to where it should be, skipping frames if needed, so its speed does not depend on frame rate.

## 3. Later milestones

- **States (M2).** An asset with named states, parameters, and transitions, such as idle to run when `speed` exceeds 0.1.
- **Events (M2).** Named markers on frames. Each fires once per pass, in order, even if its frame is skipped.
- **Later.** Skeletal animation.

## 4. Tests

- A clip with different frame durations shows the right frame at each time.
- Results are the same at 30, 60, and 144 FPS.
- Speed and looping can be changed from Lua.
- A clip without looping ends on its last frame.

## 5. Requirements owned

| Requirement | Where |
|---|---|
| ANI-001 | §2 |
| ANI-002 | §1, §2 |
| ANI-003 | §2 |
| ANI-004 | §3 |
| ANI-005 | §3 |
| ANI-006 | §3 |
