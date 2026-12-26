# Scripting

Scripts are Lua 5.4 files. Add one to an object with **Add component** in the Inspector. A script returns a table with functions that the engine calls:

```lua
local Spinner = {}

Spinner.requires = { "SpriteRenderer" }

-- These appear in the Inspector. Every object can have other values.
Spinner.properties = {
    { "speed", 90, min = -360, max = 360, tooltip = "Degrees per second" },
    { "color", Color("#FFD24AFF") },
    { "mode", "spin", choices = { "spin", "swing" } },
    { "target", Property.object() },
}

function Spinner:OnCreate()
    self.age = 0
    self:getComponent("SpriteRenderer").tint = self.color
end

function Spinner:OnUpdate(dt)
    self.age = self.age + dt
    if self.mode == "spin" then
        self.transform.rotation = self.transform.rotation + self.speed * dt
    else
        self.transform.rotation = math.sin(self.age * 2) * self.speed
    end
end

return Spinner
```

- `self` is one object's copy of the script. Put everything that belongs to the object into fields of `self`.
- `requires` lists components that the script needs. The editor adds them together with the script.
- `properties` lists what can be set in the Inspector. The default decides the type.

## When functions run

| Function | Runs |
|---|---|
| `OnCreate` | Once, as soon as the object exists. Get components here, and set up everything that can be seen, such as a position |
| `OnStart` | Once, before the first update. All objects of the scene exist by then. The object may have been drawn once already |
| `OnUpdate(dt)` | Every frame. Good for everything that is only seen |
| `OnFixedUpdate(dt)` | 60 times per second, however fast the computer is. Move characters and bodies here |
| `OnEnable`, `OnDisable` | Whenever the object or the script is turned on or off |
| `OnDestroy` | Once, before the object is gone, also at the end of the game |

Multiply speeds by `dt`, so that the game is equally fast on every computer.

## Events

Objects tell each other what happened by events. The sender does not need to know who listens. Declare an event once, usually in a file that all scripts share. This is `scripts/score.lua`:

```lua
World.defineEvent("ScoreChanged", { "score" })

local score = { value = 0 }

function score.add(points)
    score.value = score.value + points
    World.emit("ScoreChanged", { score = score.value })
end

return score
```

`require` gives every script the same table, also after a change of scene. Another script listens:

```lua
local score = require("scripts.score")

local Announcer = {}

function Announcer:OnCreate()
    World.subscribe(self, "ScoreChanged", self.onScore)
end

function Announcer:OnStart()
    score.add(10)
end

function Announcer:onScore(event)
    Log.info("The score is now " .. event.score)
end

return Announcer
```

| To listen to | Use |
|---|---|
| Your own object, such as `TriggerBegin` | `self:subscribe(event, handler)` |
| Another object, such as a button | `object:subscribe(self, event, handler)` |
| Everyone | `World.subscribe(self, event, handler)` |

A subscription ends by itself when the script is destroyed.

## Waiting

A task is a function that can wait while the game goes on:

```lua
local Blinker = {}

Blinker.requires = { "SpriteRenderer" }

function Blinker:OnCreate()
    self.sprite = self:getComponent("SpriteRenderer")
    self:start(self.blink)
    self:after(1.5, function(blinker)
        blinker.sprite.tint = Color(1, 0.4, 0.4)
    end)
end

function Blinker:blink()
    for _ = 1, 5 do
        self.sprite.enabled = false
        Wait.seconds(0.1)
        self.sprite.enabled = true
        Wait.seconds(0.2)
    end
end

return Blinker
```

`self:after` calls a function once, and `self:every` calls it again and again. `Wait.event`, `Wait.condition`, and `Wait.frame` wait for other things. Tasks end with their script.

## When something goes wrong

The **Log** panel shows errors with the file and the line. Click one to open the file at this line, if you have set a command for scripts in the preferences. An error ends only the function that made it. The script is called again in the next frame, and the rest of the game goes on. A script that does not come to an end is stopped after a while when the game runs in the editor.
