# Input

A game asks for actions, such as `jump`, and not for keys. Which inputs belong to an action is set on the page **Input** of the project settings, so keyboard and gamepad work with the same script.

| Type | Gives | Ask with |
|---|---|---|
| `button` | Pressed or not | `Input.isDown`, `Input.wasPressed`, `Input.wasReleased` |
| `axis` | -1 to 1, for example for left and right | `Input.axis` |
| `vector` | A direction with a length of at most 1 | `Input.vector` |

`wasPressed` is true once for each press, also in `OnFixedUpdate`, where no press is lost or counted twice.

## The mouse

```lua
local Pointer = {}

Pointer.requires = { "SpriteRenderer" }

function Pointer:OnUpdate()
    -- Pixels of the window become a place in the world.
    self.transform.position = Screen.toWorld(Input.mousePosition())
    local size = self.transform.scale.x + Input.mouseWheel() * 0.1
    self.transform.scale = Vec2(size, size)
end

return Pointer
```

A game that is not played with the mouse can hide the cursor. `Window.setCursor("hidden")` hides it, `Window.setCursor("visible")` shows it again, and with `"autoHide"` it is hidden while the mouse is not used. The project settings have the same choice on the page **Window**, for the start of the game.

## The full screen

This script lets a button switch between a window and the full screen:

```lua
local Switch = {}

function Switch:OnCreate()
    self:subscribe("Clicked", function()
        Window.setFullscreen(not Window.isFullscreen())
    end)
end

return Switch
```

The engine does not remember the choice of the player, so [save it](saving.md) with the other options. In the editor, a game cannot fill the screen. Try it with an [exported game](exporting.md).

## The frame rate

A game draws one frame each time the display shows a new picture. This is called vertical sync. Players may want to turn it off, or to limit the frame rate so that the computer stays cool and quiet:

```lua
local Performance = {}

function Performance:OnCreate()
    Window.setVsync(false)
    Window.setMaxFps(120)
    print("Vertical sync is " .. (Window.vsync() and "on" or "off"))
end

return Performance
```

`Window.setMaxFps(0)` removes the limit. If both are on, the lower rate wins. Some systems cannot turn vertical sync off, so let a menu show `Window.vsync()` and not the choice of the player. The project settings have both on the page **Window**, for the start of the game.

The speed of the game stays the same at every frame rate if scripts multiply movement by the `dt` of `OnUpdate`. In the editor, a game cannot change either of them.

## Contexts

A context is a set of actions that is only used at times, for example while the player drives a car. Add one in the project settings. `Input.pushContext(self, "vehicle")` turns it on, and `Input.popContext(self, "vehicle")` turns it off again. While it is on, its keys do not reach the other actions.

Menus do this by themselves. The game gets no input while a [modal menu](ui.md) is open.

## Changing keys

Players expect to choose their own keys. `Input.listen` waits for the next key, and `Input.rebind` uses and saves it:

```lua
local JumpKey = {}

function JumpKey:choose()
    Input.listen(self, { type = "button", device = "keyboard", cancel = "key:Escape" }, function(_, binding)
        if not binding then
            return -- the player changed their mind
        end
        for _, action in ipairs(Input.conflicts("jump", binding)) do
            Log.info(Input.displayName(binding) .. " is also used for " .. action)
        end
        Input.rebind("jump", 1, binding)
    end)
end

function JumpKey:OnStart()
    local first = Input.bindings("jump")[1]
    Log.info("Jump with " .. Input.displayName(first.binding))
    self:choose()
end

return JumpKey
```

`Input.resetBindings()` goes back to the keys of the project. `Input.lastDevice()` tells whether the player uses the keyboard, the mouse, or a gamepad, so that hints can show the right button.
