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
    if not self.collected and event.other.name == "Player" then
        self.collected = true
        self.gameObject:destroy()
    end
end

return Coin
```

- The file runs once in each world, even if it is also used with `require`. Instances share its functions and keep separate fields.
- Every OBJ-019 callback is supported under the same name, and all are optional. Only callbacks that exist are called, so an unused `OnUpdate` costs nothing.
- Husky sets `self.gameObject` and `self.transform`. Assigning to either is an error.
- In a scene file, the component has a `script` asset and, from M1, a `properties` object.

## 2. API

The complete M0 API is in [lua-api.md](lua-api.md). The rules behind it are:

- Properties are read and written as fields, and methods are called with a colon. Services such as `Physics` use a dot.
- Everything specific to a feature comes from Collie's registry. Husky itself provides only the values `Vec2`, `Rect`, and `Color`, what depends on Lua functions or tables, such as scripts and events, and what every object and component has, such as `getComponent`, `enabled`, and `isValid`. `mutt/husky/reference.h` lists these with their descriptions.
- From M2, a method in C++ can take a function and the script that it belongs to, such as `Input.listen(self, options, handler)`. The module calls it with that script as the first argument, like an event handler. An error in it is reported like any other. A script instance is accepted wherever a method takes a component.
- An unknown property or method is an error, so a typing mistake does not go unnoticed.

**Values.** `Vec2`, `Rect`, and `Color` cannot be modified in place. `self.transform.position.x = 5` would otherwise change a temporary copy and silently do nothing. Instead it raises an error suggesting `self.transform.position = Vec2(5, y)`.

**Handles.** GameObjects and components in Lua are handles, checked on every use. Using one after its object is destroyed raises a Lua error. `obj:isValid()` tests without raising. Two handles to the same object are the same value, so they compare equal and work as table keys.

**Reference.** [docs/wiki/reference/lua.md](../wiki/reference/lua.md) is generated from Collie's registry and Husky's own list, so it contains every bound function. The target `mutt_update_reference` writes it, and a test fails if it is out of date. Another test fails if a bound function has no description, or if no test calls it from Lua.

## 3. Errors

Every call into Lua is protected. When a script fails:

1. The error is logged with file, line, and stack trace.
2. That callback ends. Other scripts and the engine continue.
3. The script is called again next frame, and repeated errors are summarized as described in [beagle.md §1](beagle.md#1-logging).

A script file that fails to load leaves its component idle, with the error logged once.

Lua is compiled as C++ (DEC-034). Its errors are then C++ exceptions, which run destructors properly. Husky catches all of them before they reach another module. Lua's source is not modified.

An endless loop in a script freezes the game, and NFR-006 does not cover that case. Protection against this arrives in M1 (§6.3).

### 3.1 Checking a script

`whippet --check` and the [tools of an assistant](kelpie.md#33-changing) find mistakes before the game reaches a script. They check its syntax, run its file in a world without a game, and read what it declares, such as `properties` and `requires`. None of its functions is called.

- A file that declares no callbacks, and that no object in a scene or prefab has, may only be meant for `require`, so its table can contain anything.
- A file that fails while it runs is a warning, and not a mistake, because it may need objects that only exist in the game. Its syntax was still checked.

## 4. Sandbox

| Available | Not available |
|---|---|
| `string` except `dump`, `table`, `math`, `utf8`, `coroutine` | `io`, `package`, `debug` |
| `os.time`, `os.clock`, `os.date` | All other `os` functions |
| `print`, sent to the log | `dofile`, `loadfile`, `collectgarbage`, `warn` |
| The other basic functions, such as `pcall` and `setmetatable` | |
| `require`, for `res://` scripts only | Native modules |
| `load`, for text only | Precompiled bytecode, which can crash Lua |

- `require("scripts.player")` loads `res://scripts/player.lua` once and returns its result.
- Creating or changing a global variable is an error that names the variable (DEC-035). Shared libraries such as `string` are read-only, also for a script that goes through them with `pairs`.
- A table that a script passes to the engine as plain data, such as a save, can have 100 tables inside each other.

The sandbox stops scripts from reaching the operating system. It does not limit memory or processing time.

## 5. Threading and memory

There is one Lua state per `World`, used only on the main thread. Playing in the editor gets a fresh state, so nothing leaks into the edited scene. Lua's incremental garbage collector runs a small step each frame.

## 6. Later milestones

### 6.1 M1: Script properties

```lua
local Player = {}

Player.properties = {
    { "speed", 6, min = 0, tooltip = "Units per second" },
    { "lives", 3, integer = true },
    { "bodyColor", Color("#FFFFFFFF") },
    { "mode", "walk", choices = { "walk", "fly" } },
    { "target", Property.object() },
    { "platform", Property.component("Rigidbody") },
    { "hurtImage", Property.asset("Texture") },
    { "waypoints", Property.array(Vec2.zero) },
}

function Player:OnUpdate(dt)
    self.transform.position = self.transform.position + Vec2(self.speed * dt, 0)
end

return Player
```

- Properties are a list, not a table with named keys, because Lua does not keep the order of keys. A list gives the Inspector and scene files a fixed order (DEC-041).
- The default value sets the type. References, assets, and arrays have no obvious default, so they use `Property`.
- Values are fields of the instance from before `OnCreate`. Assigning one of the wrong type is an error, and a number outside its limits is clamped with a warning. They are not stored in the instance's own table, so `rawset` refuses their names.
- The value of an asset property is its path, as elsewhere in Lua. Every object has its own copy of an array.
- `integer = true` allows whole numbers only. An unknown option, a name that is used twice, or a default outside its limits is an error when the script loads.
- `min`, `max`, `step`, `tooltip`, and `label` work as they do in C++.
- A property cannot use a reserved name from [lua-api.md §1.1](lua-api.md#11-script-instances).
- A saved value of the wrong type is replaced by the default, with a warning.

**Reading properties in the editor.** The editor needs a script's properties without running the game. It runs the file once in a separate Lua state, and reads the returned table. In that state `require` works, `World.defineEvent` does nothing, and any other service call is an error. Code at the top level of a script should therefore only define things. `requires` is read in the same way, so choosing a script in the Inspector adds the components that it needs.

### 6.2 M1: Hot reload

When a script file changes, Husky reloads it and every script that uses it through `require`.

1. Load the new version of all affected files. If one that worked before fails, log the error and keep every old version running.
2. Between two frames, for each affected instance: store its property values, run OnDisable and OnDestroy, and cancel its subscriptions.
3. Create the new instance, restore the values of properties that still exist with the same type, then run OnCreate and OnEnable. OnStart runs in step 2 of the frame.

All other state is discarded, including state inside required files. Events defined by a reloaded file are defined again, also with other fields. Lua code that kept the table of an old instance can no longer use it as one. In an edit-mode world, only the property list is updated, and values that no longer match a property are kept as [unused](collie.md#52-m1-types-from-scripts).

A script that did not load when the game started can be corrected while it runs. Its saved values are then used if they are plain data. References are empty until the game is started again, because the scene file is no longer there to look them up.

### 6.3 M1: Endless loop protection

Development builds check the time every 100,000 Lua instructions. A call that has run for 5 seconds is stopped with a script error showing where it was. The error cannot be held back with `pcall`. The limit is a preference, and 0 turns it off for debugging. Games in release builds have no check. The editor and [Kelpie](kelpie.md#34-trying) set a limit in every build.

The check cannot run inside a single call of a C function, such as `string.find` with a pattern that takes very long on a long text. Such a call is only stopped after it returns.

### 6.4 M2: Coroutines and timers

```lua
function Door:OnCreate()
    self:subscribe("Opened", self.onOpened)
end

function Door:onOpened()
    self.task = self:start(function()
        Wait.seconds(1)
        self.animator:play("res://door_close.anim")
        local event = Wait.event(self.gameObject, "AnimationFinished")
        Audio.playOnce("res://sounds/thud.wav")
    end)
end
```

| Function | Effect |
|---|---|
| `self:start(fn)` | Runs `fn` as a task until its first wait, and returns the task |
| `self:after(seconds, fn)` | Calls `fn` once |
| `self:every(seconds, fn)` | Calls `fn` repeatedly. Missed calls after a slow frame are made up, so the count stays right |
| `task:cancel()`, `task:isRunning()` | Works for all three |
| `Wait.seconds(n)` | Game time |
| `Wait.unscaledSeconds(n)` | Real time, ignoring `timeScale` and pausing |
| `Wait.frame()` | Until the next frame |
| `Wait.fixedStep()` | Until the next fixed step |
| `Wait.event(object, event)` | Until the event arrives, and returns it. `World` can be used as the object |
| `Wait.condition(fn)` | Until `fn` returns true, checked once per frame |

- Waiting tasks continue in step 4, after every `OnUpdate`. Tasks waiting for a fixed step continue after `OnFixedUpdate`, and those waiting for an event continue as soon as it is delivered.
- Tasks follow the same rules as `OnUpdate`. They stop while the game is paused, unless the object has `runWhilePaused`, and while the component is disabled. The remaining time is kept. `Wait.unscaledSeconds` is the exception: it goes on during a pause.
- Time counts from the frame after the wait begins, so a wait is never too short.
- `fn` receives the script instance. The function of `after` can wait like that of `start`. The function of `every` cannot, because its calls do not wait for each other. An error in it is logged, and the next call still happens.
- An event that arrives while the task cannot continue is kept until it can. Only the first one counts.
- Cancelling a waiting task ends it at once, which also closes its `<close>` variables. A task that cancels itself runs until its next wait.
- Tasks end when their component is destroyed or reloaded.
- An error ends only that task, and is logged with the place where it was started.
- From M3, a method of a component can wait as well, such as `navGrid:waitForPath`. Its last parameter in C++ is a function that receives the result, which Husky fills in (`TypeBuilder::waitMethod`).
- Calling a `Wait` function outside a task is an error. So is calling one where the task cannot stop, such as in an event handler that the task caused, and stopping a task with `coroutine.yield`.

`start`, `after`, and `every` are reserved names from M0, so later scripts do not break.

## 7. Tests

- A script receives every callback in the documented order.
- Two objects with the same script keep separate state.
- One script calls another on the same object.
- A stale handle raises an error without crashing.
- A deliberate error reports the right file, line, and trace. One that repeats every frame leaves other scripts running.
- Every unavailable function in §4 is missing, and bytecode is refused.
- The running Lua version matches the reference.
- Entering Lua from another thread triggers the assertion.
- In M1: a declared property is saved with the scene. After a reload, it keeps its current value, other fields return to their initial values, and old subscriptions are gone.
- In M1: a reload with a syntax error leaves the old version running. Changing a required file reloads the scripts that use it.
- In M2: a task waits one second of game time, and pausing the game pauses the wait. Destroying the component ends its tasks.
- In M2: `every` makes the same number of calls at 30, 60, and 144 FPS.
- In M1: an endless loop is stopped, and other scripts continue.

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
| SCR-008 | §6.1 |
| SCR-009 | §3 |
| SCR-010 | §6.2 |
| SCR-011 | §5 |
| SCR-012 | §4 |
| SCR-013 | [mutt.md §7](mutt.md#7-build) and §7 |
| SCR-014 | §6.4 |
| SCR-015 | §6.2 |
| NFR-006 | §3, §6.3 |
