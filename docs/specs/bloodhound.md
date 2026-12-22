# Bloodhound: Navigation

| | |
|---|---|
| Target | `mutt_bloodhound` |
| First needed | M3 |
| Depends on | Basenji, Beagle, Collie, Corgi, Dachshund |

Bloodhound finds paths across tilemaps. **Status: direction only**, to be detailed before M3.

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

## 2. To settle before M3

- Support for units larger than one tile.
- Whether paths update automatically when tiles change.

## 3. Requirements owned

| Requirement | Where |
|---|---|
| NAV-001 | §1 |
| NAV-002 | §1 |
