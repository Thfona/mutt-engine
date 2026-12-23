# Bloodhound: Navigation

| | |
|---|---|
| Target | `mutt_bloodhound` |
| First needed | M3 |
| Depends on | Basenji, Beagle, Collie, Corgi, Dachshund |

Bloodhound finds paths across tilemaps. **Status: requirements confirmed, design still to be completed** before M3.

## 1. Design

- A `NavGrid` component reads a tilemap. Tiles with collision are blocked, and a tile property sets the movement cost of the rest.
- Paths are found with A*, with diagonal movement as an option. Diagonal steps cannot cut across a blocked corner.
- Scripts request a path and receive it through a callback, so the frame never waits:

  ```lua
  self.navGrid:findPath(from, to, function(path)
      if path then self.path = path end
  end)
  ```

- Searches run as background jobs on a copy of the grid, so tiles can change safely during a search.
- Callbacks run in step 1 of a later frame. A callback is dropped if its component has been destroyed.

### 1.1 Larger units

A search can be made for a unit that covers a square of several tiles (DEC-072):

```lua
self.navGrid:findPath(from, to, { size = 2 }, onPath)
```

- `size` is a whole number of tiles, 1 by default. The path then goes only where the whole square fits, and its points are the centres of that square.
- The grid stores, for each cell, the largest free square that starts there. Checking whether a unit fits is therefore one lookup, whatever its size.
- The cost of a step is the highest cost among the tiles the unit would cover.

### 1.2 Changing tiles

The grid follows the tilemap by itself, so a new search always uses the current tiles. Paths that a script already has are never changed (DEC-073). Instead, the script is told and decides:

| Addition | Meaning |
|---|---|
| `NavChanged { area }` | Event sent to the grid's object, at most once per frame. `area` is a `Rect` in world units around the changed tiles |
| `navGrid:isPathClear(path, options)` | Whether every step of a path is still free. `options` can set `size` |

If tiles change while a search is running and block its result, the search is repeated once before the callback is called.

## 2. To settle before M3

- Reading several tile layers at once, such as ground and walls.
- What happens when the target cannot be reached.

## 3. Requirements owned

| Requirement | Where |
|---|---|
| NAV-001 | §1, §1.1 |
| NAV-002 | §1, §1.2 |
