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

A `region` is in pixels from the top left, as in a `SpriteRenderer`. Durations are in seconds and must be greater than zero. A clip needs at least one frame.

## 2. Playing clips

The `Animator` component controls the `SpriteRenderer` on the same object. It [requires](corgi.md#71-m1-component-requirements) one, so adding an `Animator` adds it as well.

| Property | Default | Meaning |
|---|---|---|
| `clip` | None | Current clip |
| `playOnStart` | `true` | Start automatically |
| `speed` | `1` | 0 freezes, and negative values are rejected |
| `loop` | From the clip | Can be overridden |

| Lua | Effect |
|---|---|
| `animator:play(clip)` | Starts a clip. Playing the current clip again does not restart it, even if it has ended. It continues a clip that was stopped |
| `animator:restart()` | Returns to the first frame |
| `animator:stop()` | Stops on the current frame |
| `animator:isPlaying()` | False once a clip without looping has ended |

Animation advances in step 5, after `OnUpdate`, so a clip started in a script appears in the same frame, and its first frame gets its full time from then on. It uses game time and stops when the game is paused, unless the object is marked `runWhilePaused`.

Time carries over between frames. After a slow frame, the clip moves to where it should be, skipping frames if needed, so its speed does not depend on frame rate.

## 3. Later milestones

### 3.1 M2: States

A `.states` file describes when to change clips:

```json
{
  "format": "mutt.states",
  "version": 1,
  "parameters": { "speed": 0, "grounded": true, "attack": "trigger" },
  "start": "idle",
  "states": {
    "idle": { "clip": { "path": "res://idle.anim" } },
    "run": { "clip": { "path": "res://run.anim" }, "speedFrom": "speed" },
    "jump": { "clip": { "path": "res://jump.anim" } },
    "attack": { "clip": { "path": "res://attack.anim" } }
  },
  "transitions": [
    { "from": "*", "to": "attack", "when": [["attack"]] },
    { "from": "attack", "to": "idle", "atEnd": true },
    { "from": "*", "to": "jump", "when": [["grounded", "==", false]] },
    { "from": "jump", "to": "idle", "when": [["grounded", "==", true]] },
    { "from": "idle", "to": "run", "when": [["speed", ">", 0.1]] },
    { "from": "run", "to": "idle", "when": [["speed", "<=", 0.1]] }
  ]
}
```

```lua
self.animator:set("speed", math.abs(velocity.x))
self.animator:trigger("attack")
```

- `Animator` gains a `states` property, used instead of `clip`. `animator.state` gives the current state and can be read only.
- Parameters are numbers, `true` or `false`, or triggers. A trigger stays set until a transition uses it, or until the transitions have been checked once.
- Each frame, after the clip has moved on, transitions are checked in the order listed, and the first whose conditions all hold is taken. This repeats until none applies, up to eight times.
- `atEnd` waits for the clip to finish, so it never applies to a clip that loops. With `when` as well, both are needed. A transition without either is an error. `*` means any state except the target itself.
- A condition is `[trigger]`, or `[parameter, comparison, value]` with `==`, `!=`, `<`, `<=`, `>`, or `>=`. Only the first two work with `true` and `false`.
- A state always begins with the first frame of its clip, also if the state before used the same clip.
- `speedFrom` multiplies the clip's speed by a parameter. Below zero, it counts as zero.
- Calling `play` on an animator with states is an error, because the two would compete. So is assigning `clip` once the states are in use.
- When the file changes while the game runs, the current state and the parameters are kept where they still exist.

The editor shows a `.states` file as lists of states and transitions, not as a diagram (DEC-063).

### 3.2 M2: Events

A clip frame can name an event: `{ "region": [0, 0, 32, 32], "duration": 0.1, "event": "footstep" }`. When the frame starts, the object receives `AnimationEvent { name, clip }`.

- If a slow frame skips several animation frames, all their events are sent, in order. A clip that loops twice in one frame sends them twice.
- Starting a clip sends the event of its first frame.
- When a clip without looping ends, the object receives `AnimationFinished { clip }`.
- Events are sent in step 5, after every animator has advanced.
- A clip that repeats more than 100 times in one frame sends the events of only 100 passes.

## 4. Tests

- A clip with different frame durations shows the right frame at each time.
- Results are the same at 30, 60, and 144 FPS.
- Speed and looping can be changed from Lua.
- In M2: a character moves between idle, run, and jump from parameters. A trigger is used only once.
- In M2: an event is sent once per pass at 10, 30, and 144 FPS.
- A clip without looping ends on its last frame.

## 5. Requirements owned

| Requirement | Where |
|---|---|
| ANI-001 | §2 |
| ANI-002 | §1, §2 |
| ANI-003 | §2 |
| ANI-004 | §3.1 |
| ANI-005 | §3.2 |
