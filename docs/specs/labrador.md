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
- From M3, an asset that was made of a file of another program has an entry `origin` with that `file` and the `hash` of the asset as it was made, for [importing it again](dachshund.md#57-m3-importing-maps-from-tiled). It is not part of the index, so exported games do not contain it.
- Creating a missing `.meta` file happens during a scan (§2.1). These files belong in version control.
- Two assets with the same ID, usually from copying a file with its sidecar, are reported as an error naming both. The first path alphabetically keeps the ID until this is fixed.

M0 supports the `filter` and `wrap` texture settings, edited by hand. Editing them in the Inspector is part of RES-012 in M1.

### 2.1 Asset index

The index maps every asset ID to its path, importer, and settings. It is saved as `.mutt-cache/assets.index` in the project folder, which is not version-controlled.

```json
{
  "format": "mutt.index",
  "version": 1,
  "assets": [
    { "id": "7d3f0a9be1c24c7f8a51d2067be94f13", "path": "res://hero.png",
      "importer": "texture", "settings": { "filter": "nearest" } }
  ]
}
```

| Situation | What happens |
|---|---|
| Development build opens a project | Scans the folder, creates missing `.meta` files, and saves the index |
| Several programs open a project | One of them creates the missing `.meta` files, and the others wait for it, so that an asset never gets two IDs. `.mutt-cache/scan.lock` decides who does |
| Opened by [Kelpie](kelpie.md#4-limits) for editing | The same, but no `.meta` file is created behind a link that leads out of the project. Such an asset has an ID until the project is closed |
| Opened only to look at it, for [Kelpie](kelpie.md#4-limits) | Scans the folder, and writes neither `.meta` files nor the index. Assets without a `.meta` file have an ID until the project is closed |
| Release build opens a project | Loads the saved index and never scans. If it is missing, startup fails with a message explaining how to create it |
| `whippet --project <folder> --build-index`, any build | Scans, saves the index, and exits |
| Benchmarks and release tests | CMake builds the index first |
| Export (M2) | [Bernard](bernard.md) includes the index, so `.meta` files are not shipped |

Entries are sorted by path, so the same project always gives the same file. A release build does not check whether the index is out of date. If an indexed file is missing, loading it fails like any other missing asset.

## 3. Loading

```cpp
AssetRef<Texture> hero = assets.load<Texture>("res://hero.png");
if (const Texture* t = hero.get()) { /* ready */ }
```

- `AssetRef` is counted: the asset stays loaded while any reference exists. `AssetHandle` is not counted, and reports invalid after the asset is unloaded.
- Requesting a loaded asset returns the same one.
- Assets with no references are unloaded at the end of a scene change, or when `collect()` is called. They are not freed immediately, so two scenes that share a texture do not load it twice.
- Assets that depend on others hold references to them. A dependency cycle is an error.

**Loaders.** Modules register one loader per asset type in `registerLoaders`, described in [mutt.md §2](mutt.md#2-module-interface).

```cpp
template <class T> class AssetLoader {
public:
    using Decoded = typename T::Decoded;                              // plain data
    virtual ~AssetLoader() = default;
    virtual Result<Decoded> decode(std::span<const std::byte> bytes,
                                   const collie::Value& settings) = 0;
    virtual Result<std::unique_ptr<T>> finalize(Decoded, LoadContext&) = 0;
};

void DalmatianModule::registerLoaders(labrador::AssetManager& assets) {
    assets.addLoader<Texture>("texture", {".png"}, std::make_unique<TextureLoader>(gpu));
}
```

- `decode` must not touch shared state. `finalize` runs on the main thread and may load other assets through `LoadContext`, which records the dependency.
- M0 runs both on the main thread. M2 moves `decode` to a worker without changing any loader.
- The first name is the `importer` written in `.meta` files. A scan chooses it by file extension. Two loaders for one extension is an error, and files with no loader are ignored.

| Asset | Loader in | From |
|---|---|---|
| Texture (PNG) | Dalmatian | M0 |
| Script | Husky | M0 |
| Scene | Corgi | M0 |
| Tileset | Dachshund | M0 |
| Animation clip | Poodle | M0 |
| Font | Dalmatian. In M0 and M1, Labrador only checked the header and kept the bytes (DEC-028) | M0 |
| Audio | Basset | M2 |
| Prefab | Corgi | M2 |
| Shader, shader include, material | Dalmatian | M3 |

**Failures.** The error names the asset, the reason, and the requester. A missing texture is replaced by a magenta checkerboard. Other types return an empty reference.

## 4. Later milestones

Atomic writing itself is available from M0 through Newfoundland. NFR-007 requires it for scenes in M1.

### 4.1 M1: Import and reimport

**Settings.** A loader can name a registered struct for its settings, which the Inspector then shows.

| Texture setting | Default | Meaning |
|---|---|---|
| `filter` | `nearest` | `nearest` or `linear` |
| `wrap` | `clamp` | `clamp` or `repeat` |
| `pack` | `true` | Allow [texture packing](dalmatian.md#71-m1-texture-packing) |

**Cache.** A loader can offer a slower `import` step that turns a source file into a form that loads faster. No asset of M1 or M2 needs this step, so it was built in M3 for [custom shaders](dalmatian.md#710-m3-shader-import). `.mutt-cache/imported` has one file for each asset, which also contains the hashes of the source file and its settings, and the loader's version. If one of them is different, the asset is imported again and the file is replaced, so the cache does not grow with every change. The same holds for every other file that the import has read, even one that it looked for and did not find. When such a file changes or appears, the asset is loaded again. The cache can be deleted at any time.

An exported game gets the result of the import in place of the source file, and the loader can make it smaller first. A loader can also say that its assets are not needed in games, because only other assets read them.

**Detecting changes.** SDL has no way to watch folders, so Shepherd compares file sizes and modification times once a second, and at once when its window gains focus (DEC-043). A file is processed when it has not changed between two checks, so half-written files are not read. When a file has changed, its `.meta` file is read again as well, because `.meta` files that were made together can have the same size and time. The folder is read on another thread, because listing thousands of files takes longer than a frame. Everything else happens on the main thread, between frames.

| Change on disk | Response |
|---|---|
| Source or `.meta` file changed | Reload the asset |
| New file | Create its `.meta` file and add it to the index. References to it that were made earlier find it |
| File and `.meta` moved together | Update the path. References keep working |
| File removed | References show the placeholder, and a warning lists what used it |
| `.meta` without its source file | Warning. It is kept, in case the file returns |

**Replacing a loaded asset.** Existing references see the new version from the start of the next frame. Assets that depend on it are loaded again too. Each version has a number, and anything built from an older one, such as tile outlines, is built again. If the new version fails to load, the old one stays, and the error is logged.

**Checking a project.** When a project opens, every reference in its scenes and assets is checked. Missing assets are logged with the file that refers to them.

### 4.2 M2: Background loading

```lua
self.loading = Assets.loadAsync({ "res://boss.png", "res://boss.ogg" })
-- .progress is 0 to 1, .ready is true or false, .errors is a table
```

- Files are read and decoded by [Basenji's jobs](basenji.md#41-m2-job-system). Loaders need no changes for this, because `decode` never touched shared state.
- A loader can name the assets that its `finalize` will ask for, by overriding `references(decoded)`. They are then loaded in the background too, and finished first. A scene refers to assets without needing them itself. These are loaded only if the scene was asked for by name, so a door to the next level does not load that level's images.
- `finalize` still runs on the main thread, for at most 2 ms per frame. At least one asset is finished each frame, so loading always makes progress. Large images are [uploaded in parts](dalmatian.md#76-m2-uploading-large-images).
- Progress counts bytes, including assets found along the way. It never goes backwards.
- The returned object keeps its assets loaded for as long as the script holds it.
- Asking normally for an asset that is still loading waits for it to finish. It is not loaded twice.
- Import settings can refer to assets, such as the fallbacks of a font. They count as assets that it needs.
- `loading:cancel()` stops assets that have not finished, unless another load wants them. A failed asset does not stop the others.
- A script that drops the returned object does not stop the load. The assets are then kept until the next scene change.
- If a file changes while it is loading, it is read again.

[Loading a scene in the background](corgi.md#75-m2-loading-scenes-in-the-background) uses the same mechanism.

### 4.3 M2: Archives

`res://` reads from a source, which is either a folder or an [archive](bernard.md#42-archive-format). Game code cannot tell the difference. Whippet uses `game.pack` if it is next to the program, and otherwise the folder. Editing and development always use the folder.

Every read opens the archive on its own and reads only the part it needs, so loading several assets on different threads needs no lock. The project file is in the archive as well. The archive's index takes the place of the saved asset index, so a packed game never scans anything, not even in a development build.

### 4.4 M2: Save data

```lua
Save.write("slot1", { level = 3, coins = 120, position = Vec2(4, 2) })
local data, info = Save.read("slot1")       -- nil if it does not exist
```

| Function | Result |
|---|---|
| `Save.write(name, table)` | `true`, or `false` and a reason |
| `Save.read(name)` | The table, and `info` with `version`, `time`, and `recovered` |
| `Save.list()` | Names, times, and versions, newest first |
| `Save.delete(name)` | `true`, or `false` and a reason. Removes a save and its backup |

- Saves are stored in `user://saves/<name>.save` as readable JSON (DEC-057). A name can contain letters, digits, `-`, and `_`.
- A table can hold text, numbers, `true` and `false`, `Vec2`, `Rect`, `Color`, and other tables. Keys are either text or 1 to n in order. Anything else, such as a GameObject or a table that contains itself, is an error that names the key.
- Names that differ only in case name the same save on Windows and two saves on Linux, so a game should not use both.
- A whole number is read as an integer, also if it was written as `3.0`.
- `write` and `delete` return `false` and a reason if the disk refuses. A name or a table that cannot be saved is a mistake in the script, so it raises an error.
- `info.time` counts seconds since 1970, like `os.time()`.
- Writing is atomic, and the previous save is kept as a backup. If a save cannot be read, the backup is used and `info.recovered` is `true`. If neither can be read, the result is `nil`, and the log says why. A damaged save never replaces the backup, so a save is read before it becomes the backup, unless this game wrote it and it still looks the same.
- A file holds the engine's format version and the game's own `saveVersion` from the project file. The engine converts its own format. The game converts its data by looking at `info.version`.
- Saves are not encrypted or protected against editing.

Game settings, such as volume, use the same functions with a name like `"settings"`.

## 5. Tests

- The same texture requested twice is loaded once.
- Asset counts return to their starting value after a scene is unloaded.
- A handle to an unloaded asset reports invalid.
- Renaming an asset with its `.meta` file keeps references working.
- A project copied to another folder loads unchanged.
- `..` and wrong-case paths are rejected.
- A changed file is picked up the next time the game runs.
- A release build runs a project from its saved index, and fails with a clear message when there is none.
- A module outside the engine can add a loader for a new file type.
- In M2: assets loaded on workers match those loaded on the main thread, and no frame exceeds 33 ms while a 4096 × 4096 texture loads on the reference machine.
- In M2: the same game gives the same results from a folder and from an archive.
- In M2: every supported value survives a save and load. A damaged save is replaced by its backup. Stopping the process while saving leaves a valid file.
- In M1: a changed texture setting is saved and applied. An image saved by another program appears in the open scene.
- In M1: a reload that fails keeps the old version. A file still being written is not read.

## 6. Requirements owned

| Requirement | Where |
|---|---|
| SER-005 | §3. Audio follows in M2 |
| RES-001 | §1 |
| RES-002 | §3 |
| RES-003 | §3 |
| RES-004 | §3 |
| RES-005 | §3 |
| RES-006 | §4.2 |
| RES-007 | §2 |
| RES-008 | §1 |
| RES-009 | §1, §4.3 |
| RES-011 | §3, §4.1. The placeholder and error message are ready in M0 |
| RES-012 | §2, §4.1 |
| RES-013 | §4.1 |
| DAT-008 | §4.4 |
| NFR-007 | §4 and [newfoundland.md §3](newfoundland.md#3-files) |
