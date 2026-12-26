# Programs

Mutt comes with these programs. On Windows, their names end in `.exe`.

| Program | What it does |
|---|---|
| `shepherd` | The editor. `Mutt`, at the top of the folder, opens it and takes the same options |
| `whippet` | Runs a game without the editor |
| `bernard` | Exports a game from the command line |
| `mutt_mcp` | Gives [AI assistants](../manual/assistants.md) access to a project |
| `shadercross` | Compiles shaders. The other programs start it |

## `shepherd`

```text
shepherd [--project <folder>] [options]
```

| Option | Effect |
|---|---|
| `--project <folder>` | Opens this project at once |
| `--gpu <name>` | `d3d12` or `vulkan` |
| `--log-level <level>` | `debug`, `info`, `warning`, or `error` |

| It ends with | Meaning |
|---|---|
| 0 | It was closed |
| 1 | It could not open its window, or had to stop. The log says why |
| 2 | Wrong options |
| 3 | The system does not let it show windows |

## `whippet`

```text
whippet --project <folder> [options]
```

| Option | Effect |
|---|---|
| `--project <folder>` | The project to run |
| `--scene <path>` | Starts with this scene, such as `res://scenes/level2.scene` |
| `--check` | Loads every asset, checks every script, and ends. Useful on a build server |
| `--headless` | Runs without a window |
| `--frames <n>` | Ends after n frames |
| `--build-index` | Makes the [list of assets](../internals/assets.md#the-index) that release builds need, and ends |
| `--profile <frames> <file>` | Measures how long each part of these frames takes |
| `--resource-report <file>` | Writes at the end which assets use how much memory |
| `--gpu <name>` | `d3d12` or `vulkan` |
| `--log-level <level>` | `debug`, `info`, `warning`, or `error` |

**F3** shows colliders and paths while the game runs. F3 and `--profile` need a development build.

| It ends with | Meaning |
|---|---|
| 0 | Everything went well |
| 1 | Wrong options, or a project that cannot be opened |
| 2 | No display, or no graphics card that works |
| 3 | The first scene did not load |
| 4 | `--check` has found a mistake |

A finished game is a copy of this program. It accepts only `--check`, `--gpu`, and `--log-level`.

## `bernard`

```text
bernard --project <folder> --out <folder> [options]
```

| Option | Effect |
|---|---|
| `--out <folder>` | Where the finished game goes, outside of the project |
| `--loose` | Single files instead of `game.pack` |
| `--program <file>` | The release build of a game with [C++ code](../manual/cpp.md) |

It ends with 0, or with 1 if something went wrong. The log then says what.

## `mutt_mcp`

```text
mutt_mcp --project <folder> [--read-only] [options]
```

| Option | Effect |
|---|---|
| `--read-only` | The assistant can look, but change nothing |
| `--gpu <name>` | `d3d12`, `vulkan`, or `none`, which gives up pictures |
| `--log-level <level>` | `debug`, `info`, `warning`, or `error` |

It ends with 0 once the assistant leaves, or with 1 if the options are wrong. If the project cannot be opened, it keeps running, and tells the assistant why.

You never start it yourself. An [AI program](../manual/assistants.md#connecting) does.
