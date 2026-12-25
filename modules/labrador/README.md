# Labrador: assets

Labrador fetches files by name, shares them between those who use them, and frees them when nobody does. It also has the saves of players.

## What is in it

| Header | Contents |
|---|---|
| `asset_manager.h` | `AssetManager` loads assets, in the background if wanted, and again when a file changes. `AssetLoader` is what a module writes for a new kind of file |
| `asset.h` | `AssetRef<T>`, which keeps an asset loaded as long as it exists |
| `asset_index.h` | The list of all assets with their IDs, read from the `.meta` files |
| `virtual_path.h` | Paths that begin with `res://` for the project, and `user://` for the player's files |
| `archive.h` | `game.pack`, the single file with all assets of an exported game |
| `save_service.h` | `Save` in Lua |

## How to use it

```cpp
void showHero(labrador::AssetManager& assets, dalmatian::SpriteRenderer& sprite) {
    // Loaded only once, however often it is asked for. A missing file gives a picture that is easy to see, and an error
    // in the log.
    sprite.setSprite(assets.load<dalmatian::Texture>("res://art/hero.png"));
}
```

## More

- [Specification](../../docs/specs/labrador.md): all details, and the reasons behind them
- [Assets](https://thfona.github.io/mutt-engine/internals/assets/), in the wiki
- [Saving](https://thfona.github.io/mutt-engine/manual/saving/), in the wiki
