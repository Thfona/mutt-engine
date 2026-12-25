# Husky: Lua scripting

Husky runs the scripts of a game. It gives them everything that was described to [Collie](../collie/README.md), so it needs no code for physics, input, or the components of your game.

## What is in it

| Header | Contents |
|---|---|
| `script.h` | `Script`, the component that connects an object with a Lua file |
| `script_service.h` | One Lua state for each world. It loads scripts again when they change, and stops those that never end |
| `reference.h` | The functions that Husky adds itself, for the generated reference |

## How to use it

```lua
local Door = {
    properties = { { "speed", 2 } },
}

function Door:OnUpdate(dt)
    self.transform.position = self.transform.position + Vec2(0, self.speed * dt)
end

return Door
```

Scripts cannot reach files, the network, or other programs. They only have what the engine offers.

## More

- [Specification](../../docs/specs/husky.md): all details, and the reasons behind them
- [Scripting](https://thfona.github.io/mutt-engine/manual/scripting/), in the wiki
- [Lua reference](https://thfona.github.io/mutt-engine/reference/lua/), in the wiki
