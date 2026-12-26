# Vizsla: Input

| | |
|---|---|
| Target | `mutt_vizsla` |
| First needed | M0 |
| Depends on | Basenji, Beagle, Newfoundland, Collie, Corgi |

Vizsla turns key presses, mouse movement, and gamepad input into named actions such as "jump".

## 1. Devices

Vizsla reads the platform events collected in step 1 and keeps the state of the keyboard, mouse, and gamepads. The mouse position is in screen pixels. `Screen.toWorld(Input.mousePosition())` converts it to world coordinates. Dalmatian provides `Screen`, so input does not depend on rendering.

All connected gamepads control the same actions, unless a game asks for those of [one player](#45-m4-several-players). They can be connected and removed at any time, and removing one releases everything held on it.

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
| `key:` | `A` to `Z`, `0` to `9`, `F1` to `F12`, `Space`, `Enter`, `Escape`, `Tab`, `Backspace`, `Delete`, `Left`, `Right`, `Up`, `Down`, `Home`, `End`, `LeftShift`, `RightShift`, `LeftCtrl`, `RightCtrl`, `LeftAlt`, `RightAlt`, `Insert`, `PageUp`, `PageDown`, `CapsLock`, `NumLock`, `ScrollLock`, `PrintScreen`, `Pause`, `Menu`, `Numpad0` to `Numpad9`, `NumpadEnter`, `NumpadPlus`, `NumpadMinus`, `NumpadMultiply`, `NumpadDivide`, `NumpadPeriod`, `NumpadComma`, `NumpadEquals`, and punctuation keys by their US name, such as `Comma`. `IntlBackslash` and `IntlRo` are the keys beside the Shift keys that US keyboards do not have |
| `mouse:` | `Left`, `Middle`, `Right`, and `Back` and `Forward` on the side of many mice. `WheelUp` and `WheelDown` press an action once for each step of the wheel |
| `pad:` buttons | `South`, `East`, `West`, `North`, `Start`, `Back`, `LeftShoulder`, `RightShoulder`, `LeftStickPress`, `RightStickPress`, `DPadUp`, `DPadDown`, `DPadLeft`, `DPadRight` |
| `pad:` stick directions, from M2 | `LeftStickUp`, `LeftStickDown`, `LeftStickLeft`, `LeftStickRight`, and the same for `RightStick` |
| `pad:` analog | `LeftTrigger`, `RightTrigger`, `LeftStickX`, `LeftStickY`, `RightStickX`, `RightStickY`, and the vectors `LeftStick`, `RightStick` |

- Pushing a stick up gives a positive Y value, matching the world.
- Bindings use physical key positions and gamepad button positions. `pad:South` is A on Xbox and Cross on PlayStation controllers.
- An analog trigger bound to a button presses it above 0.5. So does a stick direction, after the dead zone. These let sticks control buttons, such as those of the `ui` context.
- The stick dead zone is circular. Values outside it are rescaled to start from zero, so there is no jump at the edge.
- An unknown binding name is an error that names the action. An unknown entry is ignored with a warning.
- A binding must suit the type of its action. A button takes keys, buttons, triggers, and stick directions. An axis also takes stick axes, and pairs of `negative` and `positive`, which are inputs that a button takes. A vector takes whole sticks.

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

Connecting and removing gamepads already works in M0. In M2, the world channel also receives `GamepadConnected` and `GamepadDisconnected`, with the gamepad's `name`, `device`, and [`player`](#45-m4-several-players), so a game can pause and show a message.

`Input.lastDevice()` returns `"keyboard"`, `"mouse"`, or `"gamepad"`, which helps a game show the right button prompts. Stick movement inside the dead zone does not count.

### 4.2 M2: Changing bindings

| Function | Effect |
|---|---|
| `Input.bindings(action)` | Table of bindings in order. Each has `binding`, or `negative` and `positive` |
| `Input.listen(self, options, handler)` | Waits for the next key, button, or stick movement, then calls `handler(self, binding)`. The input does nothing else. The table `options` can be empty. `type` is the type of the action, `"button"` by default, and decides whether a stick gives a direction, an axis, or the whole stick. `device` limits the answer to one device. `cancel` is a binding that gives `nil` |
| `Input.conflicts(action, binding)` | Other actions in the same context that already use it |
| `Input.rebind(action, index, binding, part)` | Replaces a binding. `part` is `"negative"` or `"positive"` for an axis made of two keys |
| `Input.resetBindings(action)` | Restores the project's bindings, for all actions if none is given |
| `Input.displayName(binding)` | Name to show players. Keys use the player's own keyboard layout |

- A new call to `listen` replaces the one before. Waiting ends with the script.
- `"vehicle/brake"` names the action of one context, for every function that takes an action. Without a context, the newest active one that has the action is used.

Changes work immediately. They are saved to `user://input.json` through an atomic write, and applied over the project's defaults at startup:

```json
{ "format": "mutt.input", "version": 1, "changed": { "default": { "jump": ["key:W", "pad:South"] } } }
```

 Only changed actions are stored, so a game update can still improve the others. Saved bindings for actions that no longer exist are ignored.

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
- Pushing and removing a context takes effect at the start of the next frame, so all scripts see the same contexts within a frame.
- When a context starts or stops receiving an input, that input must be released before it counts as pressed. The key that opens a menu therefore cannot also close it. A stick must return to the centre.
- `mousePosition`, `mouseDelta`, and `mouseWheel` do not belong to an action, so contexts do not affect them. The UI does, as described below.
- Actions that stop receiving input are released, and `wasReleased` reports it.

The context `ui` is built in. It is above all others, and [Papillon](papillon.md#5-input) turns it on and off. A project can give its actions other bindings under `contexts.ui.actions`, but cannot change its `blocks`.

Papillon implements `InputFilter`. After each device event, Vizsla asks it whether the `ui` context is active, whether everything else is blocked, and whether only the mouse buttons and the wheel are blocked. It then updates the actions. The filter must not run scripts, which would see an unfinished frame.

**From M3,** the filter can also say that the player is typing, for the [text field](papillon.md#72-m3-text-field). Until it says otherwise, no key reaches any context. Vizsla gives the filter the text instead, what an input method is composing, and the keys that edit: arrows, Home, End, Backspace, Delete, Enter, Escape, and Ctrl with A, C, X, or V. Those letters are the ones that are printed on the player's keyboard. A key that is held when typing begins or ends must be released before it counts.

### 4.4 M2: Losing focus

When the window loses focus, everything held is released. In the editor, this also happens when the Game view loses it. Input is ignored until focus returns, and gamepads follow the same rule. Pausing the game is a separate [setting](greyhound.md#51-m2-focus).

### 4.5 M4: Several players

A game can give devices to players, who have the numbers 1 to 8 (DEC-093). A device is `"keyboard"`, which includes the mouse, or a gamepad: `"gamepad1"`, `"gamepad2"`, and so on.

```lua
for _, device in ipairs(Input.pressedBy("join")) do
    if not Input.playerOf(device) then Input.assignDevice(device, self:newPlayer()) end
end
if Input.wasPressed("jump", 2) then ... end
```

| Function | Result |
|---|---|
| `isDown`, `wasPressed`, `wasReleased`, `axis`, `vector`, each with a player as the last argument | The same for the devices of this player alone. Without a player, all devices count, also those that belong to somebody |
| `Input.lastDevice(player)` | What this player used last |
| `Input.pressedBy(action)` | The devices that pressed a button action, with the check points of `wasPressed`. A device also counts if another one holds the action already |
| `Input.assignDevice(device, player)` | Gives the device to a player, or to nobody without a number. A player can have several devices, and a device has one player |
| `Input.playerOf(device)`, `Input.devicesOf(player)` | The player or `nil`, and a list of connected devices |

- The bindings are the same for all players. Two people at one keyboard need actions of their own, such as `jump` and `jump2`.
- What is held on a device when it is assigned must be released before it counts for the player. Otherwise, the button for joining would also make them jump.
- A gamepad that is removed leaves its number and its player behind. The next one that is connected takes this place, best one with the same name if several are free. A place without a player is only used if nobody has lost a gamepad.
- Contexts apply to all players. Only the context `ui` can [belong to one](papillon.md#52-gamepad-and-keyboard), and then takes nothing from the others.
- What belongs to whom stays when the scene changes, and is not saved.
- Mouse position, movement, and wheel have no player, since there is one pointer.

Inside, every action has nine values: one for all devices, and one for each player. Those of players without a device are not calculated.

## 5. Tests

- Press, hold, and release are correct for keyboard, mouse, and gamepad events injected through the null platform.
- One press is seen exactly once in `OnFixedUpdate` at 30, 60, and 144 FPS.
- Stick values are correct inside, at, and outside the dead zone.
- Removing a gamepad releases its input, and reconnecting it restores control.
- In M2: a changed binding works at once and after a restart. Resetting restores the default.
- In M2: each `blocks` value works as described. A key held while a context is pushed does not trigger it.
- In M4: players only control their own actions. A button for joining does nothing else. A removed gamepad gives its place to the next one.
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
| INP-010 | §4.5, [papillon.md §5.2](papillon.md#52-gamepad-and-keyboard) |
