# Labrador: Assets

| | |
|---|---|
| Target | `mutt_labrador` |
| First needed | M0 |
| Depends on | Basenji, Beagle, Newfoundland, Collie |

Labrador fetches assets by name, shares them, and puts them back when nobody needs them. It also stores save files.

## 1. Virtual paths

| Prefix | Location | Writable |
|---|---|---|
| `res://` | The project folder, or an archive in an exported game | Only by the editor |
| `user://` | The player's data folder for this game | Yes |
| `engine://` | Files built into the engine, such as the placeholder texture | No |

Paths use forward slashes and cannot contain `..`, so an asset can never be read from outside its root. Path case must match the file exactly. Development builds report a mismatch as an error on every platform, because it would otherwise work on Windows and fail on Linux.

## 2. Asset identity

Each asset has a sidecar file: `hero.png` has `hero.png.meta`.

```json
{
  "format": "mutt.meta",
  "version": 1,
  "id": "7d3f0a9be1c24c7f8a51d2067be94f13",
  "importer": "texture",
  "settings": { "filter": "nearest" }
}
```

- The ID is 128 random bits. Scenes refer to it, so an asset can be renamed or moved along with its `.meta` file.
- When a development build opens a project, it scans the folder, builds an ID-to-path index, and creates missing `.meta` files. These belong in version control.
- Two assets with the same ID, usually from copying a file with its sidecar, are reported as an error naming both. The first path alphabetically keeps the ID until this is fixed.
- Exported games use a prebuilt index and never scan.

M0 supports the `filter` and `wrap` texture settings, edited by hand. Editing them in the Inspector is part of RES-012 in M1.

## 3. Loading

```cpp
AssetRef<Texture> hero = assets.load<Texture>("res://hero.png");
if (const Texture* t = hero.get()) { /* ready */ }
```

- `AssetRef` is counted: the asset stays loaded while any reference exists. `AssetHandle` is not counted, and reports invalid after the asset is unloaded.
- Requesting a loaded asset returns the same one.
- Assets with no references are unloaded at the end of a scene change, or when `collect()` is called. They are not freed immediately, so two scenes that share a texture do not load it twice.
- Assets that depend on others hold references to them. A dependency cycle is an error.

**Loaders.** Modules register a loader per type. A loader has two steps: `decode` turns bytes into plain data, and `finalize` creates the usable asset on the main thread. M0 runs both on the main thread. M2 moves `decode` to a worker without changing any loader.

| Asset | Loader in | From |
|---|---|---|
| Texture (PNG) | Dalmatian | M0 |
| Script | Husky | M0 |
| Scene | Corgi | M0 |
| Tileset | Dachshund | M0 |
| Animation clip | Poodle | M0 |
| Font | Labrador checks the header and keeps the bytes (DEC-028). Dalmatian takes over in M2 | M0 |
| Audio | Basset | M2 |
| Prefab | Corgi | M2 |

**Failures.** The error names the asset, the reason, and the requester. A missing texture is replaced by a magenta checkerboard. Other types return an empty reference.

## 4. Later milestones

- **Import and reimport (M1).** Imported results are cached in a `.mutt-cache` folder, keyed by the source file's hash and settings. Changed files are reimported and swapped in behind existing references.
- **Background loading (M2).** `loadAsync` reports progress and completion.
- **Archives (M2).** `res://` can read from an archive written by [Bernard](bernard.md), with no change to game code.
- **Save files (M2).** `SaveStore` writes a `Value` to `user://saves/<name>.save` using an atomic write. It carries both the engine's format version and the game's own version number. Lua uses it as `Save.write` and `Save.read`.

Atomic writing itself is available from M0 through Newfoundland. NFR-007 requires it for scenes in M1.

## 5. Tests

- The same texture requested twice is loaded once.
- Asset counts return to their starting value after a scene is unloaded.
- A handle to an unloaded asset reports invalid.
- Renaming an asset with its `.meta` file keeps references working.
- A project copied to another folder loads unchanged.
- `..` and wrong-case paths are rejected.
- A changed file is picked up the next time the game runs.

## 6. Requirements owned

| Requirement | Where |
|---|---|
| SER-005 | §3. Audio follows in M2 |
| RES-001 | §1 |
| RES-002 | §3 |
| RES-003 | §3 |
| RES-004 | §3 |
| RES-005 | §3 |
| RES-006 | §4 |
| RES-007 | §2 |
| RES-008 | §1 |
| RES-009 | §1, §4 |
| RES-011 | §3. The placeholder and error message are ready in M0 |
| RES-012 | §2, §4 |
| RES-013 | §4 |
| DAT-008 | §4 |
| NFR-007 | §4 and [newfoundland.md §3](newfoundland.md#3-files) |
