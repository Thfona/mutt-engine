# File types

All files of the engine are text in the JSON format, except for `.pack` and what is in `.mutt-cache`. They work well with version control, and the editor writes them the same way every time.

## Files that the engine makes

| Ending | Contents | Made with |
|---|---|---|
| `project.mutt` | [Settings of the project](settings.md) | **New project...** |
| `.scene` | Objects and their components | **File > New scene** |
| `.prefab` | An object to use many times | Dragging an object into the Assets panel, or importing a map from Tiled |
| `.tileset` | How an image is cut into tiles, and which are solid | **+ > Tileset** |
| `.anim` | An animation clip | **+ > Animation clip** |
| `.states` | Which clip follows which | **+ > Animation states** |
| `.material` | A shader and its values | **+ > Material** |
| `.strings` | The texts of one language | **+ > String table** |
| `.meta` | The ID and import settings of the asset next to it | By itself. Keep it with the asset |

## Files that you bring

| Ending | Contents |
|---|---|
| `.png` | Images |
| `.wav`, `.ogg` | Sounds, and music as Ogg Vorbis |
| `.ttf`, `.otf` | Fonts |
| `.lua` | Scripts |
| `.hlsl`, `.hlsli` | Shaders, and code that shaders share |
| `.tmj`, `.tsj` | Maps and tilesets from [Tiled](../manual/tilemaps.md#maps-from-tiled), which are imported |

Other files can be in the folder too. The engine ignores them.

## Import settings

Select an asset to change them in the Inspector.

| Asset | Setting | Default | Meaning |
|---|---|---|---|
| Image | `filter` | `nearest` | `nearest` keeps pixels sharp, and `linear` is smooth |
| | `wrap` | `clamp` | What a **region** larger than the image shows. `repeat` repeats the image |
| | `pack` | `true` | Small images share a texture, which draws faster |
| Sound | `mode` | `auto` | `decoded` keeps it in memory, `streamed` reads it while it plays, and `auto` streams what is longer than 10 seconds |
| | `loopStart` | `0` | Seconds. A sound that repeats begins here again, so music can have an introduction |
| Font | `pixelSize` | `0` | The size that a pixel font was made for. 0 is for all other fonts |
| | `filter` | `linear` | `nearest` for pixel fonts |
| | `fallbacks` | None | Fonts to try for characters that this one lacks |

## Paths

| Begins with | Is |
|---|---|
| `res://` | The folder of the project. In a finished game, the files inside of it |
| `user://` | The folder where the game keeps what belongs to the player |
| `engine://` | A file in the engine |

Paths use `/` on every system, and upper and lower case matter.

## Folders outside of the project

| What | Windows | Linux |
|---|---|---|
| `user://`: saves, changed keys, and `logs/game.log` | `%APPDATA%\<identifier>` | `~/.local/share/<identifier>` |
| The editor: preferences and `logs/editor.log` | `%APPDATA%\Mutt Editor` | `~/.local/share/Mutt Editor` |

A game that you play in the editor uses `.mutt-cache/user` in the project instead, so that it does not touch your saves of the finished game.

## `.mutt-cache`

The engine keeps its own files for a project in this folder. Keep it out of version control. You can delete it while the editor is closed.

- The engine makes these again: the list of assets, and compiled shaders.
- These are gone then: copies of unsaved scenes, the trash with deleted files, the saves of games that you played in the editor (`user`), and recordings of the Stats panel (`captures`).
