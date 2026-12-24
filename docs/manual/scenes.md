# Scenes and prefabs

A scene is a set of objects, such as a level or a menu. An object has a name, a place, and components that give it abilities. Objects can be inside others, and then move with them.

## Prefabs

A prefab is an object that is saved as a file, together with everything inside it, so that it can be used many times.

- **Make one** by dragging an object from the Hierarchy into the Assets panel.
- **Use one** by dragging it from the Assets panel into the Scene view.
- **Change one** by opening it with a double click. All its instances change with it.
- **Change only one instance** in the Inspector. Changed values are marked. Click one with the right mouse button to go back to the value of the prefab, or to apply it to the prefab.

A prefab cannot contain other prefabs yet.

## Creating and removing objects

```lua
local Tree = {}

function Tree:OnCreate()
    self:every(0.5, self.dropBone)
end

function Tree:dropBone()
    local bone = Scene.instantiate("res://prefabs/bone.prefab", {
        position = self.transform.position + Vec2(math.random() * 4 - 2, 5),
    })
    -- The bone and everything inside it disappear at the end of the frame.
    self:after(2, function()
        if bone:isValid() then
            bone:destroy()
        end
    end)
end

return Tree
```

Ask `isValid()` before you use an object that you have kept for a while, because it can be gone.

`Scene.find("Player")` returns the first object with a name, and `Scene.findAll("Bone")` returns all of them. Both look through the whole scene, so keep the result instead of asking in every frame.

## Changing scenes

`Scene.load("res://scenes/level2.scene")` changes the scene at the end of the frame, and `Scene.reload()` starts the current one again. A large scene can be loaded while the current one goes on:

```lua
local Loader = {}

function Loader:OnStart()
    self:start(self.load)
end

function Loader:load()
    local scene = Scene.loadAsync("res://scenes/level2.scene", { activate = false })
    Wait.condition(function()
        return scene.ready
    end)
    Log.info("The next level is ready")
    Wait.seconds(1)
    scene:activate()
end

return Loader
```

An object at the top level that is marked **Persistent** in the Inspector stays when the scene changes. For numbers and text, a table from `require` is simpler, because it stays as well.

## Pausing

`Time.setPaused(true)` stops the time of the game. Only objects marked **Run while paused** go on, such as a pause menu. `Time.timeScale` makes the game slower or faster:

```lua
local SlowMotion = {}

function SlowMotion:OnStart()
    self:start(function()
        Time.timeScale = 0.3
        -- Real time, so it does not get slower itself.
        Wait.unscaledSeconds(0.5)
        Time.timeScale = 1
    end)
end

return SlowMotion
```
