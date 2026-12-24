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
| X, Y | Mirror the chosen tiles left to right, or top to bottom |
| Z | Turn the chosen tiles to the left |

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

## Finding a way

A **Nav Grid** component finds paths around everything that is solid. Add it to the object with the tilemap, or to the parent if the level has several layers. All of them must have cells of the same size.

Searching can take longer than a frame, so the path arrives later. In a task, `waitForPath` waits for it. This script follows the player:

```lua
local Follower = {}

Follower.properties = {
    { "speed", 3, min = 0 },
}

function Follower:OnStart()
    local ground = Scene.find("Ground")
    self.grid = ground:getComponent("NavGrid") or ground:addComponent("NavGrid")
    self.target = Scene.find("Player")
    self:start(self.follow)
end

function Follower:follow()
    while self.target and self.target:isValid() do
        local path = self.grid:waitForPath(self.transform.worldPosition, self.target.transform.worldPosition, { nearest = true })
        self.points, self.next = path and path.points, 2
        Wait.seconds(0.5)
    end
end

function Follower:OnUpdate(dt)
    local point = self.points and self.points[self.next]
    if not point then
        return
    end
    local way = point - self.transform.position
    local step = self.speed * dt
    if way:length() <= step then
        self.transform.position = point
        self.next = self.next + 1
    else
        self.transform.position = self.transform.position + way:normalized() * step
    end
end

return Follower
```

- `findPath` does the same with a function, for scripts without a task.
- The tile property `cost` makes a tile expensive, such as 4 for mud. Paths go around it if that is cheaper.
- `{ size = 2 }` searches for a unit that is two tiles wide and high.
- When a tile changes, the object with the grid receives the event `NavChanged`. `grid:isPathClear(path)` says whether a path can still be used.
- F3 shows the grid while the game runs from the editor or a development build.

## Maps from Tiled

The [Tiled](https://www.mapeditor.org) map editor can make maps for Mutt. Save the map as a **JSON map file** (`.tmj`), and its tilesets as `.tsj`.

1. Click **+** in the Assets panel, and choose **Import Tiled map**.
2. Choose the map and a folder of the project.
3. Drag the new prefab into the scene.

After changing the map in Tiled, right-click the prefab and choose **Import again**. What you changed on the instance in your scene stays.

| In Tiled | In Mutt |
|---|---|
| Collision shape of a tile | Collision of the tile |
| Property `solid` of a tile or a layer, set to true | Tiles without a shape are solid too |
| Object | An object with a `MapObject` component |
| Object with the property `prefab`, such as `res://bat.prefab` | An instance of that prefab. Its other properties set those of the prefab's script with the same name |

Scripts read the class and the properties of an object from its `MapObject`:

```lua
local Chest = {}

function Chest:OnStart()
    local object = self:getComponent("MapObject")
    if object and object.kind == "chest" then
        self.gold = object:get("gold") or 0
    end
end

return Chest
```

Orthogonal maps work, and isometric and hexagonal ones do not. The import says what it had to leave out.
