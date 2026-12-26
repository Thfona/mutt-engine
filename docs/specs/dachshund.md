# Dachshund: Tilemaps

| | |
|---|---|
| Target | `mutt_dachshund` |
| First needed | M0 |
| Depends on | Basenji, Beagle, Collie, Labrador, Corgi, Dalmatian, Boxer |

Dachshund draws tile-based levels and makes them solid.

## 1. Tilesets

A `.tileset` file cuts one image into tiles and describes them. Several tilemaps can share it.

```json
{
  "format": "mutt.tileset",
  "version": 1,
  "texture": { "path": "res://tiles/forest.png" },
  "tileSize": [16, 16],
  "margin": 0,
  "spacing": 0,
  "tiles": {
    "3": { "collision": "full" },
    "7": { "collision": [[0, 0], [16, 0], [16, 16]] }
  }
}
```

- Tiles are numbered from 0, left to right and top to bottom in the image. Only tiles with extra data are listed.
- `collision` is `none` (the default), `full`, or a convex polygon of 3 to 8 points in tile pixels. The polygon's origin is the tile's bottom left, with Y up, and its points stay inside the tile.
- `margin` is the empty border of the image, and `spacing` is the gap between tiles, both in pixels and 0 by default.
- If the image does not load, its placeholder is drawn and collision still works.

## 2. Tilemaps

The `Tilemap` component has a `tileset`, `cellSize` in world units as a `Vec2`, a collision `layer`, a drawing `renderLayer` and `order`, and `cells`. Without a `cellSize`, a tile's size comes from `pixelsPerUnit`. Cell (0, 0) has its bottom left corner at the position of the object.

Cells are stored in chunks of 32 × 32, and empty chunks are left out. Each chunk has 1,024 tile numbers in rows from the bottom up, with `-1` for empty. They are text that groups repeated tiles, as §5.5 describes. Files stay readable, and editing one area changes only a small part of the file. A tilemap counts its changes, and says which chunks have changed since a given count, so that [pathfinding](bloodhound.md) reads only those.

```json
"cells": { "0,0": "31x3 -1 992x7", "1,0": "1024x3" }
```

Lua can use `getTile(x, y)`, `setTile(x, y, tile)`, and `worldToCell(position)`. An empty cell is `-1`, and setting a tile that the tileset does not have is an error.

M0 has one tile layer per component. Objects with several `Tilemap` components already draw in order, which is the basis for REN-015 in M1.

## 3. Drawing

Each chunk keeps its sprite instances, stored row by row, and rebuilds them only when its tiles change. A single row can then be drawn as its own item, which vertical sorting needs in M3 so that a character can walk behind a tree made of tiles. Chunks outside the camera are skipped. Neighbouring tiles sample only inside their own region, so no gaps appear between them.

## 4. Collision without seams

If every solid tile had its own box, characters would catch on the edges between them. Dachshund merges tiles into outlines instead:

1. In each connected group of `full` tiles, keep only edges between a solid and an empty cell.
2. Join edges that continue in a straight line.
3. Send each closed outline to Boxer as a Box2D chain. Chains are built to give smooth collision across their joints.

Outlines continue across the borders of chunks, because a border would otherwise create a new seam. Changing a tile updates them before the next physics step, as described in §5.5.

- Box2D chains are one-sided, with the solid side set by point order. Outer outlines run counterclockwise, and outlines around holes run clockwise.
- Where solid tiles touch only at a corner, the outline stays at the same tile, so it never crosses itself. A chain looks at each edge and its two neighbours only, so touching itself does no harm.
- Chains have no interior. A body placed inside solid ground is not pushed out.
- Polygon tiles, such as slopes, were separate shapes in M0 and M1. They are merged from M2 (§5.4).

`Tilemap` derives from Boxer's `Collider` class, which accepts outlines as plain points, so Dachshund never uses Box2D directly.

## 5. Later milestones

### 5.1 M1: Several layers

A map with several layers is a parent GameObject with one child per layer, each with its own `Tilemap`. This needs no new component or file format. Each layer has its own tileset, drawing layer, order, and collision layer, and can be switched off like any object. **Add tile layer** in the editor creates the next child with matching cell size.

### 5.2 M1: Editing support

- `setTiles` changes many cells at once and rebuilds outlines once. If one tile is refused, nothing changes. `restoreTiles` does not check the tiles, because undo must also work after a tileset has become smaller.
- `usedArea` is the area around everything that is not empty.
- `setDimming` dims or hides the tiles for the editor. It is not a property and is never saved, unlike `opacity` (§5.7).
- `cellsInLine`, `cellsInRect`, and `connectedCells` provide the shapes for the [tile tools](shepherd.md#46-tiles).
- When a tileset's collision data changes, every tilemap using it rebuilds its outlines.

### 5.3 M2: Tile properties

A tile can have named values, which are numbers, text, or `true` and `false`. Lua reads whole numbers as integers, as those of a [`MapObject`](#57-m3-importing-maps-from-tiled):

```json
"tiles": { "12": { "properties": { "damage": 5, "surface": "lava" } } }
```

Lua reads them with `tilemap:getTileProperty(x, y, "damage")`, which returns `nil` if the tile has none, and `tilemap:findTiles("surface", "lava")`, which returns a table of cells with `x` and `y`, in rows from the bottom up. They are edited in the tileset panel.

### 5.4 M2: Slopes and one-way tiles

**Slopes.** Polygon tiles now join the merged outlines, so characters cross from flat ground to a slope without catching. Where two solid tiles share part of a cell border, that part is removed from both. The remaining edges are joined into outlines as before.

**One-way tiles.** A tile with `"oneWay": true` acts as a [one-way platform](boxer.md#73-m2-one-way-platforms). Each unbroken row of such tiles becomes one thin box along the top, a quarter of a cell high, so there are no seams within it. One-way tiles are never part of the solid outlines, and their `collision` is ignored.

### 5.5 M2: Large maps

A 1,000 × 1,000 map must meet the frame rate target. Drawing already skips chunks outside the view. Three things change:

- **Files.** Each chunk is written as text that groups repeated tiles, such as `"0,0": "31x3 -1 992x7"`. This makes typical maps many times smaller while keeping changes easy to compare. It raises the scene and prefab formats to version 2, and older files are [migrated](collie.md#53-m2-migrations) (DEC-061).
- **Changing tiles.** Outlines are kept for each chunk. A change rebuilds only those of its chunk, and of the next one if the cell is at a border.
- **Long outlines.** Where an outline crosses the border of a chunk, it is split into open chains. Each chain is given the neighbouring points as Box2D ghost points, which keeps movement across the joins smooth. An outline inside one chunk stays a closed chain.

The chunks are independent, so all of them are calculated on every worker at once when a map loads, while the main thread helps and waits. The benchmark [`tilemap_1m`](terrier.md#41-m2-additions) prints how long that takes.

### 5.6 M3: Flipped tiles and several tilesets

**Flipped and rotated tiles (DEC-070).** Each cell can be mirrored, then turned by 0, 90, 180, or 270 degrees counterclockwise. Those eight combinations cover everything Tiled can store.

- In files, a mark follows the tile number: `7f` is mirrored left to right, `7r90` is turned, and `7fr90` is both. `4x7f` is four such tiles in a row. The marks belong to the text format that M2 introduces (§5.5), so M3 needs no new version. An M2 engine reports a marked tile as an error that names the cell.
- Lua uses `setTile(x, y, tile, { flipX = true, rotation = 90 })`. Without the last argument, the tile is placed normally. `getTile` still returns only the number, and `getTileOrientation(x, y)` returns the rest.
- Collision shapes turn with the tile. A one-way tile always blocks from above.
- Only square tiles can turn by 90 or 270 degrees. `setTile` refuses others, and a file with them logs an error.
- `getTileOrientation` returns `nil` for an empty cell. Another rotation than 0, 90, 180, and 270 is an error.
- In the editor, X and Y mirror the chosen tiles as one picture, and Z turns them to the left. Fill goes by the number of a tile and ignores its orientation.
- The importer converts Tiled's three flip flags to this form.

**Several tilesets (DEC-071).** A tileset can be made of other tilesets instead of an image:

```json
{
  "format": "mutt.tileset",
  "version": 2,
  "tilesets": [
    { "first": 0, "tileset": { "path": "res://tiles/forest.tileset" } },
    { "first": 1000, "tileset": { "path": "res://tiles/town.tileset" } }
  ]
}
```

- A tile's number is `first` plus its number in the smaller tileset. Tiled numbers its tiles the same way. The importer leaves gaps between the ranges, so a tileset can grow without changing the map.
- The importer creates one combined tileset for each map. A `Tilemap` still has exactly one tileset, so painting, scripts, collision, and pathfinding work without changes.
- Collision and tile properties stay in the smaller tilesets, and maps that share a tileset share its data.
- All parts must have the same tile size. A combined tileset cannot contain another combined one.
- The number of a tile must be below 16,777,216. A tile that lies between the ranges does not exist. If a tileset has more tiles than fit before the next range, the rest is left out, with a warning.
- A part that is missing leaves its tiles empty. The others stay as they are.
- A tileset with an image is still written as version 1, because nothing about it changed.
- In the editor, the palette shows one part at a time. Collision and properties are edited in the parts.
- A chunk that uses several images is drawn with one call for each. Tiles in a layer never overlap, so their order does not matter.

### 5.7 M3: Importing maps from Tiled

**Files.** The importer reads maps and tilesets in Tiled's JSON format, `.tmj` and `.tsj` (DEC-078). Tiled saves and exports it without a plugin, and the engine needs no reader for XML. For a `.tmx` or `.tsx` file, the message says how to export it.

| Supported | Refused, with a message |
|---|---|
| Orthogonal maps of a fixed size, and infinite ones | Isometric and hexagonal maps |
| Tiles as numbers or uncompressed Base64 | Compressed tiles |
| Tilesets in the map or in files of their own | Tilesets made of separate images, or of another image than a PNG |
| Tile, object, and group layers | Objects made from a template. Tiled can detach them when it exports |

Image layers, text objects, animated tiles, parallax, tint colours, and blend modes are left out, and one warning lists them.

**Result.** Assets > Import Tiled map asks for the `.tmj` file and a folder in the project, and writes:

| File | Content |
|---|---|
| `<map>.prefab` | The map. A scene uses it as an [instance](corgi.md#73-m2-prefabs) |
| `<tileset>.tileset` | One for each tileset, with collision shapes and properties. The image is copied beside it if it is not in the project yet |
| `<map>.tileset` | The combined tileset (§5.6), if there are several |

- **Layers.** Each tile layer is a child with a `Tilemap`, in the order of the map, and each group is an object with its layers as children. Offsets, opacity, and visibility are kept. An `opacity` property is added to `Tilemap` for this. Layers of tiles and of objects get increasing values of `order`.
- **Hidden layers.** What is hidden in Tiled is not drawn, but it is still solid, and scripts still find it. Many maps have such a layer only for collision.
- **Place.** The bottom left corner of the map is at the origin of the prefab. Rows are flipped, because Tiled counts downwards. A pixel is one pixel of `pixelsPerUnit`. An infinite map has no corner, so its origin is that of Tiled, and does not move when the map grows.
- **Tilesets.** Layers of tiles can only use tilesets whose tiles are as large as those of the map. All of these are in the combined tileset. A tile's class becomes its property `kind`. If an earlier import made a tileset from the same file, it is used and updated, wherever it is in the project, so several maps can share it.
- **Collision.** The first shape in Tiled's collision editor becomes the tile's `collision`: a rectangle that covers the tile is `full`, and others must be convex with at most 8 points. The boolean property `solid` of a tile makes it `full` if it has no shape. The same property of a tile layer sets `solid` of its `Tilemap`, which does this for all of its tiles, so that the tileset and other maps that use it stay as they are. Layers without solid tiles get no collision.
- **Objects.** Each object is a child with a `MapObject` component, which has `kind` (Tiled's class), `size`, `points` for polygons and lines, and `properties`. Tile objects also get a `SpriteRenderer`, and the class and the properties of their tile, unless they have their own. The object is in the middle of its area, and an ellipse counts as the rectangle around it. `closed` tells a polygon from a line. A map, a group, or a layer that has a class or properties gets a `MapObject` too.
- **Prefabs for objects.** If the text property `prefab` of an object is the path of a prefab, the object becomes an instance of it. Other properties with the name of a property that a script on its root declares are set there, if the type fits. The rest is left out, with a warning. The instance gets the place and the rotation of the object, and not its size.
- **Properties** can be text, numbers, `true` and `false`, colours, files, and references to other objects. Lua reads them with `mapObject:get("name")`. A property that is a class or a list is left out with a warning, and so is a file outside of the project.

**Again.** Importing the same map again updates these files. File IDs are made from the IDs that Tiled gives to layers and objects, so changes to an instance in a scene, and references to its objects, are kept. Files that someone has changed since the last import, or that this map did not make, are listed in a question before they are replaced. Ends of lines do not count, because version control changes them. The whole import is one undo step.

The map file is not needed by the game and is not an asset. The `.meta` file of everything that an import makes has an [`origin`](labrador.md#2-asset-identity): the file it was made of, relative to the project if possible, and a hash of what was written. The prefab uses it for **Import again** in the menu of the prefab.

## 6. Tests

- In M3: a tile in each of its eight orientations is drawn, collides, and survives a round trip.
- In M3: a character crosses the border between solid tiles from two tilesets without catching.
- In M3: a map saved by Tiled with several layers, two tilesets, flipped tiles, a group, and object properties imports with every tile, shape, and value in place. Importing a changed map again keeps an override and a reference in a scene.
- In M3: every refused feature gives a message that names it, and writes nothing.

- Two tilemaps share one tileset.
- Solid tiles block the player, and others do not.
- A character and a sliding box cross 100 adjacent tiles at constant speed with no unexpected contacts, including across chunk borders.
- Outlines are correct for a single tile, an L shape, a ring with a hole, and tiles touching at a corner.
- Changing a tile updates collision before the next step, and concerns only the chunks around it.
- In M2: a script reads a tile's property. A character walks from flat tiles onto a slope and back without catching.
- In M2: a 1,000 × 1,000 map meets the frame rate target while the camera moves, and changing one tile takes less than 1 ms.
- In M2: a character crosses the join between two chains of a long outline without unexpected contacts.
- In M1: background, main, and foreground layers draw in order.

## 7. Requirements owned

| Requirement | Where |
|---|---|
| REN-014 | §2, §3 |
| REN-015 | §2, §5.1 |
| REN-016 | §1 |
| REN-017 | §5.3 |
| REN-019 | §1, §4 |
| REN-020 | §3, §5.5 |
| REN-021 | §5.6, §5.7 |
| PHY-021 | §4 |
