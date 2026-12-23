# Vizsla: Input

| | |
|---|---|
| Target | `mutt_vizsla` |
| First needed | M0 |
| Depends on | Basenji, Beagle, Newfoundland, Collie, Corgi |

Vizsla turns key presses, mouse movement, and gamepad input into named actions such as "jump".

## 1. Devices

Vizsla reads the platform events collected in step 1 and keeps the state of the keyboard, mouse, and gamepads. The mouse position is in screen pixels. `Screen.toWorld(Input.mousePosition())` converts it to world coordinates. Dalmatian provides `Screen`, so input does not depend on rendering.

In M0, all connected gamepads control the same actions. Assigning gamepads to separate players is not covered by the SRS.

## 2. Actions

Actions are defined in the `input` section of the project file.

```json
{
  "deadZone": 0.15,
  "actions": {
    "jump": { "type": "button", "bindings": ["key:Space", "pad:South"] },
    "move": { "type": "axis",
              "bindings": [{ "negative": "key:A", "positive": "key:D" }, "pad:LeftStickX"] },
    "aim":  { "type": "vector", "bindings": ["pad:RightStick"] }
  }
}
```

| Type | Value | How bindings combine |
|---|---|---|
| `button` | Pressed or not | Any pressed binding presses the action |
| `axis` | -1 to 1 | The value furthest from zero wins |
| `vector` | `Vec2` with a length of at most 1 | The longest vector wins |

| Prefix | Names |
|---|---|
| `key:` | `A` to `Z`, `0` to `9`, `F1` to `F12`, `Space`, `Enter`, `Escape`, `Tab`, `Backspace`, `Delete`, `Left`, `Right`, `Up`, `Down`, `LeftShift`, `RightShift`, `LeftCtrl`, `RightCtrl`, `LeftAlt`, `RightAlt`, and punctuation keys by their US name, such as `Comma` |
| `mouse:` | `Left`, `Middle`, `Right` |
| `pad:` buttons | `South`, `East`, `West`, `North`, `Start`, `Back`, `LeftShoulder`, `RightShoulder`, `LeftStickPress`, `RightStickPress`, `DPadUp`, `DPadDown`, `DPadLeft`, `DPadRight` |
| `pad:` analog | `LeftTrigger`, `RightTrigger`, `LeftStickX`, `LeftStickY`, `RightStickX`, `RightStickY`, and the vectors `LeftStick`, `RightStick` |

- Pushing a stick up gives a positive Y value, matching the world.
- Bindings use physical key positions and gamepad button positions. `pad:South` is A on Xbox and Cross on PlayStation controllers.
- An analog trigger bound to a button presses it above 0.5.
- The stick dead zone is circular. Values outside it are rescaled to start from zero, so there is no jump at the edge.
- An unknown binding name is an error that names the action.

## 3. Reading actions

```lua
if Input.wasPressed("jump") then ... end
local x = Input.axis("move")
```

| Function | Result |
|---|---|
| `isDown(action)` | Held now |
| `wasPressed(action)`, `wasReleased(action)` | Changed since the last check point |
| `axis(action)`, `vector(action)` | Current value |
| `mousePosition()` | Pointer position in screen pixels |
| `mouseDelta()` | Pointer movement, using the same check points as `wasPressed` |
| `mouseWheel()` | Wheel movement, positive away from the player, using the same check points |

**Presses in fixed updates.** Frames and fixed steps do not line up. At 144 FPS many frames have no fixed step, and at 30 FPS each has two. A simple per-frame flag would lose some jumps and double others. So `wasPressed` depends on where it is called:

- In `OnUpdate`, it covers changes since the previous frame.
- In `OnFixedUpdate`, it covers changes since the previous fixed step. When a frame runs several steps, only the first sees the press.

A press and release within one frame still counts as a press. An unknown action name raises an error in Lua.

## 4. Later milestones

- **Hotplugging (M2).** M0 opens gamepads present at startup. From M2 they can be connected and removed during play.
- **Rebinding (M2).** Player changes are saved in `user://input.json` and applied over the project's defaults.
- **Contexts (M2).** Named sets of actions on a stack. The top context can consume input so lower ones do not receive it. Papillon uses this to keep UI clicks out of gameplay.
- **Focus loss (M2).** All held input is released.

## 5. Tests

- Press, hold, and release are correct for keyboard, mouse, and gamepad events injected through the null platform.
- One press is seen exactly once in `OnFixedUpdate` at 30, 60, and 144 FPS.
- Stick values are correct inside, at, and outside the dead zone.
- By hand: the sample game can be completed with a gamepad.

## 6. Requirements owned

| Requirement | Where |
|---|---|
| INP-001 | §1 |
| INP-002 | §1 |
| INP-003 | §1 |
| INP-004 | §2 |
| INP-005 | §4 |
| INP-006 | §2, §3 |
| INP-007 | §4 |
| INP-008 | §4 |
| INP-009 | §4 |
