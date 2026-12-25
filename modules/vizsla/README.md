# Vizsla: input

Vizsla turns keys, mouse buttons, and gamepads into the actions of a game, such as `jump`. Scripts ask for actions, so players can change the keys, and everything works with a gamepad too.

## What is in it

| Header | Contents |
|---|---|
| `input_service.h` | `InputService`, which is `Input` in Lua, and `InputFilter`, with which the UI takes clicks before the game sees them |
| `actions.h` | Actions, bindings, and contexts, and how they are read from the project file |

## How to use it

In Lua:

```lua
function Player:OnUpdate(dt)
    if Input.wasPressed("jump") then
        self:jump()
    end
end
```

Actions are set up in the project settings of the editor. In C++, the service belongs to the world:

```cpp
bool wantsToJump(corgi::World& world) {
    const Result<bool> pressed = world.service<vizsla::InputService>()->wasPressed("jump");
    return pressed && *pressed;
}
```

## More

- [Specification](../../docs/specs/vizsla.md): all details, and the reasons behind them
- [Input](https://thfona.github.io/mutt-engine/manual/input/), in the wiki
