# Vizsla: Input

| | |
|---|---|
| Target | `mutt_vizsla` |
| First needed | M0 |
| Depends on | Basenji, Beagle, Newfoundland, Collie, Corgi |

Vizsla turns key presses, mouse movement, and gamepad input into named actions such as "jump".

## 1. Devices

Vizsla reads the platform events collected in step 1 and keeps the state of the keyboard, mouse, and gamepads. The mouse position is in screen pixels. `Screen.toWorld(Input.mousePosition())` converts it to world coordinates. Dalmatian provides `Screen`, so input does not depend on rendering.

In M0, all connected gamepads control the same actions. Assigning gamepads to separate players is not covered by the SRS. They can be connected and removed at any time, and removing one releases everything held on it.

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
- A binding must suit the type of its action. A button takes keys, buttons, and triggers. An axis also takes stick axes, and pairs of `negative` and `positive`, which are keys, buttons, or triggers. A vector takes whole sticks.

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

Handlers of physics events count as part of their fixed step. While the game is paused there are no fixed steps, so presses during a pause are never seen by them.

A press and release within one frame still counts as a press. An unknown action name raises an error in Lua, and so does a function that does not suit the type of the action.

## 4. Later milestones

M2 adds the following.

### 4.1 M2: Connecting gamepads

Connecting and removing gamepads already works in M0. In M2, the world channel also receives `GamepadConnected` and `GamepadDisconnected`, with the gamepad's `name`, so a game can pause and show a message.

`Input.lastDevice()` returns `"keyboard"`, `"mouse"`, or `"gamepad"`, which helps a game show the right button prompts. Stick movement inside the dead zone does not count.

### 4.2 M2: Changing bindings

| Function | Effect |
|---|---|
| `Input.bindings(action)` | Table of bindings in order. Each has `binding`, or `negative` and `positive` |
| `Input.listen(self, options, handler)` | Waits for the next key, button, or stick movement, then calls `handler(self, binding)`. The input does nothing else. `options` can set `device` and `cancel`, a binding that gives `nil` |
| `Input.conflicts(action, binding)` | Other actions in the same context that already use it |
| `Input.rebind(action, index, binding, part)` | Replaces a binding. `part` is `"negative"` or `"positive"` for an axis made of two keys |
| `Input.resetBindings(action)` | Restores the project's bindings, for all actions if none is given |
| `Input.displayName(binding)` | Name to show players. Keys use the player's own keyboard layout |

Changes work immediately. They are saved to `user://input.json` through an atomic write, and applied over the project's defaults at startup. Only changed actions are stored, so a game update can still improve the others. Saved bindings for actions that no longer exist are ignored.

### 4.3 M2: Contexts

A context is a named set of actions. Actions defined directly in `input`, as in M0, belong to the `default` context, which is always active.

```json
"contexts": {
  "vehicle": { "blocks": "bound", "actions": { "brake": { "type": "button", "bindings": ["key:Space"] } } }
}
```

```lua
Input.pushContext(self, "vehicle")     -- removed by popContext, or when this script is destroyed
Input.popContext(self, "vehicle")
```

Active contexts form a stack. An input goes to the newest context first, and `blocks` decides what the ones below receive:

| `blocks` | Contexts below receive |
|---|---|
| `nothing` | Everything |
| `bound` (default) | Everything except inputs that this context uses |
| `all` | Nothing |

- If several active contexts have an action with the same name, the newest one is used.
- When a context starts or stops receiving an input, that input must be released before it counts as pressed. The key that opens a menu therefore cannot also close it.
- Actions that stop receiving input are released, and `wasReleased` reports it.

[Papillon](papillon.md#5-input) adds the built-in `ui` context and blocks input for modal canvases in the same way. For this, Vizsla works in two parts from M2: it reads devices, lets registered filters block inputs, then updates actions.

### 4.4 M2: Losing focus

When the window loses focus, everything held is released. Input is ignored until focus returns, and gamepads follow the same rule. Pausing the game is a separate [setting](greyhound.md#51-m2-focus).

## 5. Tests

- Press, hold, and release are correct for keyboard, mouse, and gamepad events injected through the null platform.
- One press is seen exactly once in `OnFixedUpdate` at 30, 60, and 144 FPS.
- Stick values are correct inside, at, and outside the dead zone.
- Removing a gamepad releases its input, and reconnecting it restores control.
- In M2: a changed binding works at once and after a restart. Resetting restores the default.
- In M2: each `blocks` value works as described. A key held while a context is pushed does not trigger it.
- By hand: the sample game can be completed with a gamepad.

## 6. Requirements owned

| Requirement | Where |
|---|---|
| INP-001 | §1 |
| INP-002 | §1 |
| INP-003 | §1 |
| INP-004 | §2 |
| INP-005 | §1, §4.1 |
| INP-006 | §2, §3 |
| INP-007 | §4.2 |
| INP-008 | §4.3 |
| INP-009 | §4.3 |
