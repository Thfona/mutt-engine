# Platformer

One level, and a doghouse to visit. The dog jumps over gaps, and collects coins.

This was the first game made with the engine, before there was an editor. Look here for how the files of a project look as text, and for the smallest scripts that make a platformer. Several tests of the engine play this level.

## Try it

Open this folder in the editor with **Open project...**, and press **Shift+F5**. Or start it from the main folder of the repository, after [building](../../README.md#building):

```text
build/dev/modules/whippet/whippet --project samples/platformer
```

The [keys](https://thfona.github.io/mutt-engine/samples/#the-platformer) are in the wiki.

## How it is made

| Place | Contents |
|---|---|
| `project.mutt` | The settings: actions, layers, gravity, and the first scene |
| `scenes` | The level and the inside of the doghouse |
| `scripts/player.lua` | Running and jumping |
| `scripts/progress.lua` | The coins, which are remembered in both scenes |
| `scripts/coin.lua`, `goal.lua`, `level.lua`, `home.lua` | One short script for each thing |
| `animations`, `art`, `tiles.tileset` | The clips, the pictures, and the tiles |

The Python scripts in `tools` made the art and the scenes. You do not need them to play or change the game. They replace the files that they made.

[`platformer_editor`](../platformer_editor/README.md) is the same game, made with the editor. To begin a game of your own, follow [the tutorial](https://thfona.github.io/mutt-engine/tutorial/first-game/).
