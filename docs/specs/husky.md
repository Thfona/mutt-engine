# Husky: Lua Scripting

| | |
|---|---|
| Target | `mutt_husky` |
| First needed | M0 |
| Depends on | Basenji, Beagle, Collie, Labrador, Corgi |
| Third-party | Lua 5.4.9 (private) |

Husky runs gameplay scripts written in Lua. It exposes whatever other modules registered with [Collie](collie.md) and contains no code specific to physics, rendering, or input.

## 1. Scripts as components

A script file returns a table. The `Script` component names the file, and each component gets its own instance.

```lua
local Coin = {}

function Coin:OnCreate()
    self.collected = false
    self:subscribe("TriggerBegin", self.onTouched)
end

function Coin:OnUpdate(dt)
    self.transform.rotation = self.transform.rotation + 90 * dt
end

function Coin:onTouched(event)
    if not self.collected and event.other:getName() == "Player" then
        self.collected = true
        self.gameObject:destroy()
    end
end

return Coin
```

- The file runs once. Instances share its functions and keep separate fields.
- Every OBJ-019 callback is supported under the same name, and all are optional. Only callbacks that exist are called, so an unused `OnUpdate` costs nothing.
- Husky sets `self.gameObject` and `self.transform`. Assigning to either is an error.
- In a scene file, the component has a `script` asset and, from M1, a `properties` object.

## 2. API

| Need | Example |
|---|---|
| Component on this object | `self:getComponent("Rigidbody")` |
| Another script on this object | `self:getScript("res://scripts/health.lua")`, which returns its instance |
| Property | `body.mass = 2` |
| Method | `body:applyImpulse(Vec2(0, 5))` |
| Find an object | `Scene.find("Door")` |
| Create an object | `Scene.createObject("Bullet")` |
| Change scene | `Scene.load("res://scenes/level2.scene")` |
| Events | `self:subscribe("DoorOpened", fn)`, `World.emit("DoorOpened", {door = d})` |
| Services | `Input`, `Physics`, `Time`, `Log`, `Camera` |

`subscribe` listens to the script's own object. `World.subscribe(self, name, fn)` listens to the world channel. Lua can declare new event types with `World.defineEvent("DoorOpened", {"door"})`; emitting an undeclared event or field is an error.

**Values.** `Vec2`, `Rect`, and `Color` cannot be modified in place. `self.transform.position.x = 5` would otherwise change a temporary copy and silently do nothing. Instead it raises an error suggesting `self.transform.position = Vec2(5, y)`.

**Handles.** GameObjects and components in Lua are handles, checked on every use. Using one after its object is destroyed raises a Lua error. `obj:isValid()` tests without raising. Two handles to the same object compare equal.

**Reference.** The build generates the scripting reference from Collie's registry, so it lists every bound function. A test fails if a bound function has no description or no test.

## 3. Errors

Every call into Lua is protected. When a script fails:

1. The error is logged with file, line, and stack trace.
2. That callback ends. Other scripts and the engine continue.
3. The script is called again next frame, and repeated errors are summarized as described in [beagle.md §1](beagle.md#1-logging).

A script file that fails to load leaves its component idle, with the error logged once.

Lua is compiled as C++ (DEC-034). Its errors are then C++ exceptions, which run destructors properly. Husky catches all of them before they reach another module. Lua's source is not modified.

An endless loop in a script freezes the game, and NFR-006 does not cover that case. From M1, development builds will stop a callback that runs longer than a set limit, 5 seconds by default, and report where it was.

## 4. Sandbox

| Available | Not available |
|---|---|
| `string`, `table`, `math`, `utf8`, `coroutine` | `io`, `package`, `debug` |
| `os.time`, `os.clock`, `os.date` | All other `os` functions |
| `print`, sent to the log | `dofile`, `loadfile` |
| `require`, for `res://` scripts only | Native modules |
| `load`, for text only | Precompiled bytecode, which can crash Lua |

- `require("scripts.player")` loads `res://scripts/player.lua` once and returns its result.
- Creating or changing a global variable is an error that names the variable (DEC-035). Shared libraries such as `string` are read-only.

The sandbox stops scripts from reaching the operating system. It does not limit memory or processing time.

## 5. Threading and memory

There is one Lua state per `World`, used only on the main thread. Playing in the editor gets a fresh state, so nothing leaks into the edited scene. Lua's incremental garbage collector runs a small step each frame.

## 6. Later milestones

- **Script properties (M1).** Declared in the script, shown in the Inspector, and saved with the scene:

  ```lua
  Player.properties = { speed = 6, jumpHeight = { default = 3, min = 0 } }
  ```

- **Hot reload (M1).** Affected scripts restart: OnDisable, OnDestroy, then a new instance with OnCreate, OnEnable, and OnStart. Current property values carry over. All other state and event subscriptions are discarded. If the new file has an error, the old version keeps running.
- **Coroutines and timers (M2).** `self:start(fn)` runs a coroutine that can wait for seconds, the next frame, or an event. Waits use game time and stop when the component is destroyed.

## 7. Tests

- A script receives every callback in the documented order.
- Two objects with the same script keep separate state.
- One script calls another on the same object.
- A stale handle raises an error without crashing.
- A deliberate error reports the right file, line, and trace. One that repeats every frame leaves other scripts running.
- Every unavailable function in §4 is missing, and bytecode is refused.
- The running Lua version matches the reference.
- Entering Lua from another thread triggers the assertion.

## 8. Requirements owned

| Requirement | Where |
|---|---|
| TEC-004 | Introduction |
| SCR-001 | §1, §5 |
| SCR-002 | §1 |
| SCR-003 | §1 |
| SCR-004 | §1 |
| SCR-005 | §2 |
| SCR-006 | §2 |
| SCR-007 | §2 |
| SCR-008 | §6 |
| SCR-009 | §3 |
| SCR-010 | §6 |
| SCR-011 | §5 |
| SCR-012 | §4 |
| SCR-013 | [mutt.md §7](mutt.md#7-build) and §7 |
| SCR-014 | §6 |
| SCR-015 | §6 |
| NFR-006 | §3 |
