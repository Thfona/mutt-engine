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
