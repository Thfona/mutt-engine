# Good Boy

A platformer with three levels. A dog collects bones, watches out for spikes, and runs home.

It shows how a small but whole game is made with Lua alone, from its menu to its ending. Look here for menus, options, saves, keys that players can change, music, slopes, and moving platforms.

## Try it

Open this folder in the editor with **Open project...**, and press **Shift+F5**. Or start it from the main folder of the repository, after [building](../../README.md#building):

```text
build/dev/modules/whippet/whippet --project samples/good_boy
```

The [keys](https://thfona.github.io/mutt-engine/samples/#good-boy) are in the wiki.

## How it is made

| Place | Contents |
|---|---|
| `scenes` | The menu, three levels, and the ending |
| `prefabs` | What every level has: bones, platforms, the display with health, and the windows for pause and options |
| `scripts/player.lua` | Running, jumping, and getting hurt |
| `scripts/game.lua` | What outlives a change of scene, and what is saved |
| `scripts/level.lua`, `goal.lua` | The beginning and the end of a level |
| `scripts/options.lua` | Volumes, fullscreen, and keys, which are saved too |
| `tiles.tileset` | The tiles, with their collision |

The Python scripts in `tools` made the art, the sounds, and the levels. You do not need them to play or change the game. They replace the files that they made, so do not run them after you have changed those in the editor.

## More

- [Your first game](https://thfona.github.io/mutt-engine/tutorial/first-game/) builds the beginning of such a game step by step
- [Saving](https://thfona.github.io/mutt-engine/manual/saving/), [input](https://thfona.github.io/mutt-engine/manual/input/), and [menus](https://thfona.github.io/mutt-engine/manual/ui/), in the wiki
- `licenses` has the licence of the font
