# Bloodhound: navigation

Bloodhound finds the way through a map, for enemies and companions.

## What is in it

| Header | Contents |
|---|---|
| `nav_grid.h` | `NavGrid`, a component for the parent of the tilemaps. Solid tiles block the way, and others can cost more |
| `nav_map.h` | The search itself, on a grid without any objects |
| `nav_service.h` | Runs searches in the background, and returns their results in a fixed order |

## How to use it

In Lua:

```lua
self.grid:findPath(self.transform.position, self.target.transform.position, function(path)
    if path then
        self:follow(path)
    end
end)
```

`NavChanged` tells when the map has changed, so that a path can be searched again.

## More

- [Specification](../../docs/specs/bloodhound.md): all details, and the reasons behind them
- [Tilemaps and paths](https://thfona.github.io/mutt-engine/manual/tilemaps/), in the wiki
