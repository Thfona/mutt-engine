# Tilemaps

A tileset is an image that is divided into tiles of the same size. A tilemap is a grid that is painted with them.

1. Select the image, click **+** in the Assets panel, and choose **Tileset**.
2. Open the tileset. The Tiles panel shows it. On its page **Tileset**, under **Collision**, click the tiles that are solid.
3. On the page **Paint**, choose the tileset, and click **Create tilemap**.
4. Choose a tile and paint in the Scene view.

| Key | Tool |
|---|---|
| B | Brush |
| D | Eraser |
| U | Rectangle |
| G | Fill |
| I | Take a tile from the map |

Use several tilemaps for things in front of and behind the player. Each one has its own layer for drawing.

## Collision

| Kind | Use it for |
|---|---|
| Full | Ground and walls |
| Polygon | Slopes, and other shapes with 3 to 8 points |
| One-way | Platforms that can be jumped through from below |
| None | Everything that is only seen |

Solid tiles that touch each other become one shape, so nothing gets caught between them.

## Tile properties

A tile can have values with a name, such as `damage` for spikes. They are added on the page **Tileset**, under **Properties**. This script hurts whatever stands on such a tile:

```lua
local Feet = {}

function Feet:OnStart()
    self.ground = Scene.find("Ground"):getComponent("Tilemap")
end

function Feet:OnFixedUpdate()
    local column, row = self.ground:worldToCell(self.transform.worldPosition)
    local damage = self.ground:getTileProperty(column, row, "damage")
    if damage then
        Log.info("Ouch! That costs " .. damage)
    end
end

return Feet
```

`findTiles` finds all cells with a value, for example to put something there when the level starts:

```lua
local Warnings = {}

function Warnings:OnStart()
    local ground = Scene.find("Ground"):getComponent("Tilemap")
    for _, cell in ipairs(ground:findTiles("damage", 1)) do
        Log.info("There are spikes in column " .. cell.x)
    end
    -- Changes a tile while the game runs. -1 makes the cell empty.
    ground:setTile(4, 2, -1)
end

return Warnings
```
