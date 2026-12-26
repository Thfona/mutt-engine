# Bloodhound: Navigation

| | |
|---|---|
| Target | `mutt_bloodhound` |
| First needed | M3 |
| Depends on | Basenji, Beagle, Collie, Corgi, Dachshund |

Bloodhound finds paths across tilemaps.

## 1. Design

- A `NavGrid` component reads every `Tilemap` on its object and the descendants. With a map of [several layers](dachshund.md#51-m1-several-layers), it therefore belongs on the parent. All of them must have the same cell size and be placed on the same grid, without rotation.
- A cell is blocked if any layer has a tile with collision there, or if no layer has a tile. One-way tiles do not block.
- The tile property `cost` sets the movement cost of the rest, 1 by default and at least 1. The highest cost among the layers counts.
- Paths are found with A*, with diagonal movement as an option. Diagonal steps cannot cut across a blocked corner.
- Scripts request a path and receive it through a callback, so the frame never waits:

  ```lua
  self.navGrid:findPath(from, to, function(path)
      if path then self.path = path.points end
  end, { nearest = true })
  ```

- Searches run as background jobs on a copy of the grid, so tiles can change safely during a search.
- Callbacks run in step 1 of a later frame, in the order of the requests. A callback is dropped if the grid has been destroyed, or the script that asked. A search that takes long holds back those after it, but never the frame.
- The copy is shared between searches and made again only after tiles have changed. Only the [chunks](dachshund.md#2-tilemaps) with changes are read then. Starting a search therefore costs almost nothing, and 100 in one frame run on the workers.

| `NavGrid` property | Default | Meaning |
|---|---|---|
| `diagonal` | `true` | Allow diagonal steps, which cost 1.41 times as much |
| `costProperty` | `"cost"` | Name of the tile property |

| Option of `findPath` | Default | Meaning |
|---|---|---|
| `size` | `1` | See §1.1 |
| `nearest` | `false` | If the target cannot be reached, go to the reachable cell nearest to it |
| `maxCost` | None | Give up beyond this cost |

- The result has `points`, a list of world positions, `cost`, and `complete`, which is `false` for a path to the nearest cell. If there is no path, it is `nil`.
- Points in a straight line are left out. The first point is the centre of the starting cell, and the last one is `to` itself if the path is complete and `size` is 1.
- If the start is blocked, as for a character that stands partly on a wall, the nearest free cell within two cells is used.
- The options come last, like in the rest of the API, and can be left out.
- `findPath` returns a request with `cancel()`. In a [task](husky.md#64-m2-coroutines-and-timers), `navGrid:waitForPath(from, to, options)` returns the path directly. Collie marks such a method as one that waits, and Husky passes it a function that continues the task. If the grid is destroyed meanwhile, the result is `nil`, so that no task waits forever.
- Among paths of the same cost, the same one is always chosen, whatever the number of workers.
- `navGrid:costAt(position)` returns the cost of a cell, or `nil` if it is blocked. `F3` shows the grid with the debug shapes in development builds, on the channel `navigation`.
- A grid covers the smallest rectangle around all tiles, with at most 4096 × 4096 cells or as many in another shape. That needs about 80 MB. Each worker that searches also keeps 16 bytes for each cell, up to 268 MB on the largest grid.
- A grid without a tilemap, with tilemaps that do not fit together, or with too many cells, makes these functions fail with an error that says why. The Inspector shows the same text.

### 1.1 Larger units

A search can be made for a unit that covers a square of several tiles (DEC-072):

```lua
self.navGrid:findPath(from, to, onPath, { size = 2 })
```

- `size` is a whole number of tiles from 1 to 255, 1 by default. The path then goes only where the whole square fits, and its points are the centres of that square.
- The grid stores, for each cell, the largest free square that starts there. Checking whether a unit fits is therefore one lookup, whatever its size.
- The cost of a step is the highest cost among the tiles the unit would cover.

### 1.2 Changing tiles

The grid follows the tilemap by itself, so a new search always uses the current tiles. Paths that a script already has are never changed (DEC-073). Instead, the script is told and decides:

| Addition | Meaning |
|---|---|
| `NavChanged { area }` | Event sent to the grid's object, at most once per frame, in step 1. `area` is a `Rect` in world units around the changed tiles. A new tile that makes no difference for paths is no change |
| `navGrid:isPathClear(path, options)` | Whether every step of a path is still free. `options` can set `size` |

If tiles change while a search is running and block its result, the search is repeated once before the callback is called.

## 2. Tests

- Paths avoid blocked tiles, prefer cheap ones, and never cut a corner, on maps with a known best path. Random maps with a fixed seed give the same cost as a simple search that tries everything.
- Ground and walls in two layers form one grid.
- An unreachable target gives `nil`, or the nearest cell if asked.
- Units of two and three tiles take the wide way around a narrow gap.
- A changed tile is reported once with its area, and a search that it blocks is repeated.
- 100 requests in one frame on a map of 256 × 256 cells keep every frame under 33 ms on the reference machine, as the benchmark `paths_100`.

## 3. Requirements owned

| Requirement | Where |
|---|---|
| NAV-001 | §1, §1.1 |
| NAV-002 | §1, §1.2 |
