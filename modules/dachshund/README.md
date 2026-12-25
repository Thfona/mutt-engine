# Dachshund: tilemaps

Dachshund builds levels from tiles. It draws them, and makes them solid without seams on which a character could catch.

## What is in it

| Header | Contents |
|---|---|
| `tilemap.h` | `Tilemap`, a grid of tiles, with functions to read and change single cells |
| `tileset.h` | `Tileset`, which cuts a picture into tiles, and says what is solid |
| `map_object.h` | `MapObject`, which keeps the properties of objects from the Tiled editor |
| `cells.h` | Lines, rectangles, and connected areas of cells, for the tools of the editor |

## How to use it

In Lua, for a wall that can be broken:

```lua
local map = self.wall:getComponent("Tilemap")
local x, y = map:worldToCell(position)
map:setTile(x, y, -1)
```

Levels are painted in the panel **Tiles** of the editor, or imported from Tiled.

## More

- [Specification](../../docs/specs/dachshund.md): all details, and the reasons behind them
- [Tilemaps](https://thfona.github.io/mutt-engine/manual/tilemaps/), in the wiki
