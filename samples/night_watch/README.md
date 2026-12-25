# Night Watch

A small role-playing game seen from above. Five sheep are lost in a dark forest. A dog brings them home, and barks at the wolves.

It shows what a game needs that is not a platformer. Look here for light, particles, shaders, enemies that find their way, talking, maps from Tiled, scenes for the inside of a house, and two languages.

## Try it

Open this folder in the editor with **Open project...**, and press **Shift+F5**. Or start it from the main folder of the repository, after [building](../../README.md#building):

```text
build/dev/modules/whippet/whippet --project samples/night_watch
```

The [keys](https://thfona.github.io/mutt-engine/samples/#night-watch) are in the wiki.

## How it is made

| Place | Contents |
|---|---|
| `scenes` | The menu, the farm, the forest, the inside of the house, and the ending |
| `maps` | The farm and the forest as Tiled maps (`.tmj`), and what the import made of them |
| `prefabs` | The dog, sheep, wolves, trees, lights, and windows |
| `scripts/dog.lua`, `sheep.lua`, `wolf.lua` | The animals. Sheep and wolves find their way with a `NavGrid` |
| `scripts/herd.lua` | Which sheep follow the dog, and in which order |
| `scripts/talk.lua`, `choices.lua` | Conversations |
| `scripts/game.lua` | What outlives a change of scene, and what is saved |
| `shaders` | Water, the darkness of the night, and the flash when somebody is hurt |
| `text` | All texts, in every language |

To change a map, open its `.tmj` file in Tiled, save it, and import it again in the editor.

The Python scripts in `tools` made the art, the sounds, the maps, and the scenes. You do not need them to play or change the game. They replace the files that they made, so do not run them after you have changed those in the editor or in Tiled.

## More

- [Tilemaps and paths](https://thfona.github.io/mutt-engine/manual/tilemaps/), [shaders](https://thfona.github.io/mutt-engine/manual/shaders/), [particles](https://thfona.github.io/mutt-engine/manual/particles/), and [languages](https://thfona.github.io/mutt-engine/manual/languages/), in the wiki
- `licenses` has the licence of the font
