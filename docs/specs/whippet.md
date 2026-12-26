# Whippet: Game Runner

| | |
|---|---|
| Target | `whippet` (program) |
| First needed | M0 |
| Depends on | all runtime modules, through `mutt_engine` |

Whippet is a small, fast Greyhound: the program that runs a game without the editor. An exported game is a copy of Whippet and its assets.

## 1. Usage

```text
whippet --project <folder> [options]
```

| Option | Effect |
|---|---|
| `--project <folder>` | The project to run. By default, the folder containing the program |
| `--scene <path>` | Start with this scene instead of `startScene` |
| `--headless` | No window or GPU |
| `--frames <n>` | Exit after n frames |
| `--build-index` | Create the [asset index](labrador.md#21-asset-index) and exit, without a window |
| `--gpu <name>` | `d3d12` or `vulkan` |
| `--log-level <level>` | Lowest severity to log |
| `--check` | From M2. Load every asset without a window, [check every script](husky.md#31-checking-a-script), then exit |
| `--profile <frames> <file>` | From M2, in development builds. Write a [capture](beagle.md#32-m2-profiling) |
| `--resource-report <file>` | From M2. Write a [resource report](beagle.md#33-m2-resource-report) when the game ends |

`--headless` always advances 1/60 of a second per frame. With `--frames`, it does not wait between frames.

When `project.mutt` or `game.pack` is in the same folder as the program, as in an exported game, only `--gpu`, `--log-level`, and `--check` are accepted. Players therefore cannot load other content by passing arguments. This applies to every build type.

## 2. Startup

1. Start logging and the platform layer.
2. Find and read `project.mutt`.
3. Create the window from the [`window` settings](mutt.md#61-window-settings) and the GPU device, unless headless. Then start the engine and its modules.
4. Create the first scene's world, load the scene, and run the loop until the window closes or the game quits.

A log file that cannot be written is only a warning, and the game starts without one. If any other step fails, Whippet logs the reason, shows a message box unless headless, and exits. Mistakes in the arguments are only written to the console.

| Exit code | Meaning |
|---|---|
| 0 | Normal exit |
| 1 | Invalid arguments or project, or no asset index in a release build |
| 2 | No usable display or GPU |
| 3 | The first scene failed to load |
| 4 | `--check` found an asset that does not load |

From M2, the release build on Windows does not open a console window. It still writes to the console it was started from. The first line of its log is the [version](mutt.md#75-versions-and-releases) of the engine.

**Debug drawing.** In development builds, F3 shows or hides the `physics` channel, and from M3 the `navigation` channel, of [debug drawing](beagle.md#2-debug-drawing). The game receives the key as well. Release builds ignore it.

## 3. The M0 sample

`samples/platformer` is the M0 exit test: scenes made without an editor, with a tilemap level, an animated player using the character controller, coins, a doghouse as the goal that loads a second scene, a following camera, and keyboard and gamepad control.

### 3.1 Sample assets

| Asset | Source |
|---|---|
| Player, tiles, coin, goal | Simple original pixel art, drawn by the script `samples/platformer/tools/make_art.py` |
| Font | Silkscreen Regular from the [Google Fonts repository](https://github.com/google/fonts/tree/main/ofl/silkscreen), under the SIL Open Font License 1.1 |

- Tiles are 32 × 32 pixels, which is one world unit at the default `pixelsPerUnit`. The player has idle, run, and jump animations.
- The scenes are written by `tools/make_level.py` from a text picture of the level, because a chunk of a tilemap has 1,024 numbers.
- The PNG files are committed along with the script, so building or running the sample does not need Python. The script always produces the same images.
- The font's licence is committed next to it as `OFL.txt`. The repository's own licence does not cover the font.
- The font is loaded but not drawn in M0 (DEC-028).
- No other third-party assets are used. The art is a placeholder and can be replaced without code changes, as long as the file names and frame sizes stay the same.

### 3.2 M2: The sample game

`samples/good_boy` is the M2 exit test: a small complete platformer about a dog collecting bones (DEC-065). It is exported on both platforms in every CI run.

| Part | Shows |
|---|---|
| Main menu, options, and pause menu | UI, gamepad navigation, rebinding, volume, and from M3 the full screen and a cursor that is hidden in the levels |
| Three short levels | Slopes, one-way and moving platforms, prefabs, camera bounds, tile properties |
| In-game display | Text, images, and a health bar |
| Music and sound effects | Crossfades, groups, streaming |
| Progress and settings | Saves, restored after a restart |

It uses the same kind of assets as the M0 sample: original pixel art and sounds made by scripts in its `tools` folder, and fonts under the SIL Open Font License. The music is a simple original tune made the same way, and stored as Ogg Vorbis. The scripts are not needed for building.

The scenes and prefabs are written by `tools/make_scenes.py` from pictures of the levels, like those of the M0 sample. They are ordinary files that the editor opens and changes. The first dog, its house, and most tiles are those of the M0 sample. `make_sounds.py` needs `ffmpeg` to write the music as Ogg Vorbis.

### 3.3 M3: Night Watch

`samples/night_watch` is a small role-playing game seen from above, and the M3 exit test (DEC-081). A sheepdog looks for five lost sheep at night and leads them home, past wolves.

| Part | Uses |
|---|---|
| The farm and the forest, two maps in Tiled's format | Tiled import, flipped tiles, several tilesets |
| The house, which is loaded in addition to the farm | Several scenes |
| Trees and fences | Vertical sorting, nested prefabs |
| Lantern, moon, and windows | Lighting |
| Wolves that follow the dog, sheep that follow its trail, and mud that slows both | Pathfinding with costs, `NavChanged` when a bridge falls |
| Owls and a stream | Positional audio |
| Dust, fireflies, and a flash when the dog is hurt | Particles, custom shaders |
| The name of the dog, and two languages | Text field, language tables |

- **How it goes.** The farmer gives the dog a lantern, without which the forest is too dark to enter. A sheep that the dog finds follows it, also from one scene to the next. A bark drives wolves away. After three bites, the dog wakes up at home, and the sheep behind it have run back. The bridge falls once the dog has crossed it, so the way home leads through a ford with mud.
- **Files.** `tools/make_maps.py` writes the maps as Tiled would, and Tiled can open and change them. The prefabs in `maps` are what the editor's import makes of them. A test imports the maps again and expects no difference. The target `mutt_update_samples` keeps a new result.
- **The rest.** `tools/make_scenes.py`, `make_art.py`, and `make_sounds.py` work as for Good Boy. The languages are English and German.
- **Saves.** The name, the sheep at home, the lantern, and the bridge are saved. Sheep that are still following are not.

Like Good Boy, it has original art and sound, runs from start to finish in a test, and is exported in every CI run. Together, the two games show that the engine is not made for one kind of game (SER-003).

## 4. Tests

- Whippet builds and runs with Shepherd excluded.
- The sample runs headless for 600 frames in CI without errors, and a test completes its level with simulated keyboard and gamepad input.
- By hand: the sample can be completed on Windows and Linux.
- F3 shows and hides the outlines of colliders in development builds, and does nothing in release builds.
- A missing project, a missing index, and an invalid scene return the documented exit codes.
- With `project.mutt` or `game.pack` beside the program, `--scene` and `--project` are refused.
- In M2: a test plays the sample game headless from the menu to the ending, using nothing but input that it chooses from what is ahead. It restarts the program after the first level and goes on from there.
- In M2: every button of the pause menu and the options is reached with a gamepad. The volume and a changed key are still there after a restart.
- In M3: a test plays Night Watch from the menu to the ending, using nothing but input. It types a name, restarts the program after the first sheep, and finds the way back after the bridge has fallen. Others cover the wolves and both languages, and pictures of five places are compared.
- In M3, by hand: Night Watch is completed on Windows and Linux, and a name is entered with an input method.
- In M2, by hand: the exported sample game is completed on a clean Windows machine and a clean Linux machine.

## 5. Requirements owned

| Requirement | Where |
|---|---|
| SER-006 | §4 and [mutt.md §1.1](mutt.md#11-dependencies) |
