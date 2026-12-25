# Mutt Engine

A general-purpose 2D game engine for Windows and Linux, with a visual editor and Lua scripting. It is written in C++20, and its modules are named after dog breeds.

![Good Boy, one of the sample games](docs/wiki/images/good_boy.png)

**To make a game**, you do not need this repository:

1. [Download the engine](https://thfona.github.io/mutt-engine/install/) from the [latest release](https://github.com/Thfona/mutt-engine/releases/latest). There is nothing to install.
2. Start the editor with `Mutt`, at the top of the folder.
3. Follow [Your first game](https://thfona.github.io/mutt-engine/tutorial/first-game/), which takes about 30 minutes.

The [wiki](https://thfona.github.io/mutt-engine/) has everything else about using the engine: a [manual](https://thfona.github.io/mutt-engine/manual/), the [Lua reference](https://thfona.github.io/mutt-engine/reference/lua/), and [how the engine works inside](https://thfona.github.io/mutt-engine/internals/).

The rest of this page is for people who build or change the engine itself.

## Building

You need CMake 3.25 or later, Ninja, Git, and a C++20 compiler. Everything else is downloaded at a pinned version.

```text
cmake --preset dev
cmake --build --preset dev
ctest --preset dev
```

- **Windows:** run these from the *x64 Native Tools Command Prompt for VS 2022*, which provides CMake, Ninja, and the compiler.
- **Linux:** install the packages listed under `LINUX_PACKAGES` in [action.yml](.github/actions/set-up/action.yml).

The first configure also builds the shader compiler, which takes a few minutes.

| Preset | For |
|---|---|
| `dev` | Daily work: optimized, with checks and development features |
| `debug` | Stepping through the code: not optimized |
| `release` | What players get, without development features. The editor needs it to export games |

In Visual Studio Code, open this folder and install the recommended extensions. Choose the `dev` preset, then press F5 to debug the editor, a sample, or a test program.

## Running

| Program | What it does | Start it with |
|---|---|---|
| Editor | Makes games | `build/dev/Mutt` |
| Player | Runs a game | `build/dev/modules/whippet/whippet --project samples/good_boy` |
| Export | Makes a game that runs on its own | `build/dev/modules/bernard/bernard --project samples/good_boy --out <folder>` |
| Access for AI assistants | Is started by the assistant | `build/dev/modules/kelpie/mutt_mcp --project <folder>` |

To use your own build in place of a download, [copy the programs into a folder](https://thfona.github.io/mutt-engine/install/#building-it-yourself).

## Finding your way

| Folder | Contents |
|---|---|
| [`modules`](modules) | The engine, in 21 modules. Each has a README that says what it does and how to use it, its code, and its tests |
| [`engine`](engine/README.md) | The library that starts the modules together |
| [`samples`](samples) | Five games, each with a README |
| [`docs/wiki`](docs/wiki) | The pages of the wiki |
| [`docs/specs`](docs/specs/README.md) | How each module does its work, and why |
| [`cmake`](cmake) | Functions for the build, and the versions of all libraries |

The modules and how they depend on each other are on [one page of the wiki](https://thfona.github.io/mutt-engine/internals/modules/).

## Contributing

Read [AGENTS.md](AGENTS.md) first. It has the rules for changes, and applies to people as well as to AI agents. The [requirements](docs/2D_Game_Engine_SRS.md) say what the engine must do, and the [architecture](docs/specs/mutt.md) how its parts fit together.

- Every change is made in a pull request, and is merged when all checks pass on both systems.
- A change that people who make games will notice also changes the wiki. To see it as a website, follow [these steps](docs/specs/mutt.md#86-documentation).
- To publish a new version, follow [these steps](docs/specs/mutt.md#75-versions-and-releases).

## License

[MIT](LICENSE). The libraries in the engine have [their own licences](third_party/licenses).
