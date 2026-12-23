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
- `collision` is `none` (the default), `full`, or a convex polygon of 3 to 8 points in tile pixels. The polygon's origin is the tile's bottom left, with Y up.

## 2. Tilemaps

The `Tilemap` component has a `tileset`, `cellSize` in world units, a collision `layer`, a drawing `renderLayer` and `order`, and `cells`. Without a `cellSize`, a tile's size comes from `pixelsPerUnit`.

Cells are stored in chunks of 32 × 32, and empty chunks are left out. Each chunk lists 1,024 tile numbers in rows from the bottom up, with `-1` for empty. Files stay readable, and editing one area changes only a small part of the file.

```json
"cells": { "0,0": [3, 3, 3, -1, "..."], "1,0": ["..."] }
```

Lua can use `getTile(x, y)`, `setTile(x, y, tile)`, and `worldToCell(position)`.

M0 has one tile layer per component. Objects with several `Tilemap` components already draw in order, which is the basis for REN-015 in M1.

## 3. Drawing

Each chunk keeps its sprite instances and rebuilds them only when its tiles change. Chunks outside the camera are skipped. Neighbouring tiles sample only inside their own region, so no gaps appear between them.

## 4. Collision without seams

If every solid tile had its own box, characters would catch on the edges between them. Dachshund merges tiles into outlines instead:

1. In each connected group of `full` tiles, keep only edges between a solid and an empty cell.
2. Join edges that continue in a straight line.
3. Send each closed outline to Boxer as a Box2D chain. Chains are built to give smooth collision across their joints.

Outlines cover the whole tilemap, not single chunks, because a chunk border would create a new seam. Changing a tile rebuilds only its connected group, before the next physics step.

- Box2D chains are one-sided, with the solid side set by point order. Outer outlines run counterclockwise, and outlines around holes run clockwise.
- Where solid tiles touch only at a corner, the outline is split there, because a chain must not touch or cross itself.
- Chains have no interior. A body placed inside solid ground is not pushed out.
- Polygon tiles, such as slopes, are separate shapes in M0. Joins between a slope and flat ground can therefore still catch. Merging them is planned with slope support (PHY-020) in M2.

Boxer offers a `ChainCollider` interface for this, so Dachshund never uses Box2D directly.

## 5. Later milestones

- **Tile properties (M2).** Custom values readable from Lua.
- **Large maps (M2).** A 1,000 × 1,000 map meets the frame rate target. Chunks may need a more compact file format.
- **Tiled import (M3).** Layers and object properties. Tiled uses Y-down, so rows are flipped.
- **Later.** Animated and isometric tiles.

### 5.1 M1: Several layers

A map with several layers is a parent GameObject with one child per layer, each with its own `Tilemap`. This needs no new component or file format. Each layer has its own tileset, drawing layer, order, and collision layer, and can be switched off like any object. **Add tile layer** in the editor creates the next child with matching cell size.

### 5.2 M1: Editing support

- `setTiles` changes many cells at once and rebuilds outlines once.
- `cellsInLine`, `cellsInRect`, and `connectedCells` provide the shapes for the [tile tools](shepherd.md#46-tiles).
- When a tileset's collision data changes, every tilemap using it rebuilds its outlines.

## 6. Tests

- Two tilemaps share one tileset.
- Solid tiles block the player, and others do not.
- A character and a sliding box cross 100 adjacent tiles at constant speed with no unexpected contacts, including across chunk borders.
- Outlines are correct for a single tile, an L shape, a ring with a hole, and tiles touching at a corner.
- Changing a tile updates collision before the next step.
- In M1: background, main, and foreground layers draw in order.

## 7. Requirements owned

| Requirement | Where |
|---|---|
| REN-014 | §2, §3 |
| REN-015 | §2, §5.1 |
| REN-016 | §1 |
| REN-017 | §5 |
| REN-018 | §5 |
| REN-019 | §1, §4 |
| REN-020 | §3, §5 |
| REN-021 | §5 |
| REN-022 | §5 |
| PHY-021 | §4 |
