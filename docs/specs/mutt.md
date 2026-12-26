# Mutt: Engine Architecture

This document covers everything that spans modules. Individual behaviour is in the module specs, listed in the [README](README.md).

## 1. Structure

Mutt is a set of static libraries, one per module, plus these programs:

| Program | Purpose |
|---|---|
| `whippet` | [Runs games](whippet.md) |
| `shepherd` | [Edits them](shepherd.md) |
| `bernard` | [Exports them](bernard.md) |
| `mutt_mcp` | [Gives AI assistants access to a project](kelpie.md) |
| `Mutt` | Opens the editor from the top of a download |

The library `mutt_engine` links the runtime modules together and is what all of them use, except for the last.

### 1.1 Dependencies

A module may include headers only from the modules in its row. Every module may also use Basenji and, apart from Basenji itself, Beagle.

| Module | Also depends on | Third-party library (private) |
|---|---|---|
| Basenji | none | none |
| Beagle | none | none |
| Newfoundland | none | SDL3 |
| Collie | none | nlohmann/json |
| Labrador | Newfoundland, Collie | none |
| Corgi | Collie, Labrador | none |
| Vizsla | Newfoundland, Collie, Corgi | none |
| Dalmatian | Newfoundland, Collie, Labrador, Corgi | SDL3 (SDL_GPU, PNG loading), SDL_ttf from M2 |
| Boxer | Collie, Corgi | Box2D |
| Husky | Collie, Labrador, Corgi | Lua |
| Dachshund | Collie, Labrador, Corgi, Dalmatian, Boxer | none |
| Poodle | Collie, Labrador, Corgi, Dalmatian | none |
| Greyhound | Newfoundland, Collie, Corgi | none |
| Basset | Newfoundland, Collie, Labrador, Corgi | SDL_mixer, SDL3 |
| Papillon | Collie, Labrador, Corgi, Vizsla, Dalmatian | none |
| Bloodhound | Collie, Corgi, Dachshund | none |
| Bernard | Newfoundland, Collie, Labrador | none |
| Whippet | all runtime modules | none |
| Shepherd | all runtime modules, Bernard | Dear ImGui |
| Kelpie | all runtime modules, Shepherd | none |
| Terrier (the library) | all runtime modules | Catch2 |

"Runtime modules" means everything from Basenji to Bloodhound in this table, and `mutt_engine`, which starts them. The program `bernard` also uses `mutt_engine`, and the programs and tests of Terrier also use Whippet, Bernard, and Kelpie. The graph has no cycles, and `cmake/check_public_headers.py` enforces the table. CMake alone would not, because a module that is linked passes on those that it links itself.

```mermaid
graph BT
  Labrador --> Newfoundland & Collie
  Corgi --> Labrador
  Vizsla --> Corgi
  Dalmatian --> Corgi
  Boxer --> Corgi
  Husky --> Corgi
  Greyhound --> Corgi
  Basset --> Corgi
  Dachshund --> Dalmatian & Boxer
  Poodle --> Dalmatian
  Papillon --> Dalmatian & Vizsla
  Bloodhound --> Dachshund
  Engine[mutt_engine] --> Dachshund & Poodle & Papillon & Bloodhound & Husky & Greyhound & Basset
  Whippet --> Engine
  Shepherd --> Engine & Bernard
  Kelpie --> Shepherd
  Bernard --> Labrador
```

The diagram omits Basenji, Beagle, Terrier, and links already implied by another arrow.

Three consequences are worth knowing:

- **Husky does not depend on Boxer, Dalmatian, or any other feature module.** Modules describe their types and functions to Collie, and Husky exposes whatever Collie knows. Adding a module never means editing Husky.
- **Dachshund is separate from Dalmatian** because tilemaps need both drawing and collision, and the renderer should not know about physics.
- **Boxer draws its debug shapes through an interface in Beagle**, so physics does not depend on rendering.

### 1.2 Repository layout

```text
CMakeLists.txt
cmake/                      dependency pins, compiler settings
modules/<breed>/
  include/mutt/<breed>/     public headers
  src/                      private code
  tests/                    this module's tests
engine/                     the mutt_engine library: project files and module startup
samples/                    sample games
third_party/                 licences of all libraries
docs/2D_Game_Engine_SRS.md  what the engine must do
docs/specs/                 how each module works
docs/wiki/                  the website for people who make games, see §8.6
```

### 1.3 Hiding third-party libraries

Public headers never include third-party headers. A CI script, `cmake/check_public_headers.py`, scans `modules/*/include` and `engine/include`, and fails if one does. It also checks the includes of every module's libraries and programs against the table in §1.1.

Dalmatian and Shepherd need raw SDL objects, such as the window. Newfoundland provides these through `src/interop/sdl_interop.h`, which is not a public header. CMake exposes that folder to those two modules only. It also passes SDL's own events to a hook, because Dear ImGui reads them itself.

Dalmatian does the same for the GPU with `src/interop/gpu_interop.h`, which only Shepherd may use.

## 2. Module interface

Any module that adds components, services, or per-frame work implements one interface, declared in Corgi. External C++ game modules use the same one.

```cpp
class Module {
public:
    virtual ~Module() = default;
    virtual std::string_view name() const = 0;
    virtual std::string_view projectSection() const { return {}; }   // empty: no settings
    virtual void registerTypes(collie::TypeRegistry&) {}
    virtual void registerLoaders(labrador::AssetManager&) {}
    virtual Result<void> configure(const collie::Value& section) { return {}; }
    virtual void addSystems(World&) {}
    virtual void shutdown() {}
};
```

`Engine`, in `mutt_engine`, owns the modules and calls these functions:

| When | Calls, in dependency order |
|---|---|
| Startup | `registerTypes` on every module, then `registerLoaders` on every module, then `configure` on every module |
| A world is created | `addSystems` on every module |
| Exit | Worlds are destroyed, then `shutdown` runs in reverse order |

If `configure` fails, startup stops with that error. The editor calls it again when the project settings change. The new settings are for worlds that are created later, and an error leaves the old ones in place. A module with a section missing from the project file receives an empty object and uses its defaults.

Built-in modules that need a device receive it through their constructor. For example, `Engine` creates Vizsla with the `Platform` and Dalmatian with the `Platform` and a `GpuDevice`. No module looks these up globally.

A game with C++ code links its modules at build time and passes them to `Engine`. `mutt_add_game` makes its programs, whose `main` calls `runGame` from `mutt_whippet`, `runEditor` from Shepherd, or `runServer` from Kelpie, so they have every option of the standard programs. A game that uses only Lua runs on the prebuilt Whippet program. The sample `samples/cpp_module` is built and run in CI to prove that no engine change is needed.

### 2.1 Worlds

A `World` is one running instance of a game: its loaded scenes, physics simulation, and systems. The engine has no global "current scene". This lets the editor hold an edited world and a playing world together, and leaves room for several loaded scenes in M3.

### 2.2 Systems and services

A system is per-world code that runs in one phase of the frame. A service is a per-world object that scripts can call.

```cpp
enum class Phase { Input, Start, FixedUpdate, Physics, PhysicsEvents,
                   Update, Animation, Camera, Structure, Render };

class System {
public:
    virtual ~System() = default;
    virtual Phase phase() const = 0;
    virtual int order() const { return 0; }                 // lower runs first
    virtual bool runsInEditMode() const { return false; }   // see §2.3
    virtual void run(World&, const FrameTime&) = 0;
};

void BoxerModule::addSystems(World& world) {
    auto& physics = world.addService<PhysicsService>();     // registered with Collie
    world.addSystem<PhysicsStep>(physics);
}
```

Systems in the same phase with the same order run in the order they were added.

The phases map to the steps in §3 in order. Step 3 covers `FixedUpdate`, `Physics`, and `PhysicsEvents`, and step 5 covers `Animation` and `Camera`. Every other step is one phase.

### 2.3 Edit mode

A `World` is created in play mode or edit mode. Shepherd shows the open scene in an edit-mode world (DEC-042), where:

- Lifecycle callbacks are never called, and scripts are not started.
- Only systems with `runsInEditMode()` run. These are the ones that resolve transforms and draw.

Edit mode arrives with the editor in M1, but it sets three rules that apply from M0:

1. **Systems find components by asking the world**, using `world.each<SpriteRenderer>(...)`. Built-in components must not register themselves in `OnEnable`, or they would be invisible in the editor.
2. **Built-in components react to property changes in their setters**, not in callbacks.
3. **Collider outlines are drawn from component properties**, not from Box2D, so they appear without a simulation.

## 3. Frame order

[Greyhound](greyhound.md) runs these phases, which match RUN-004. Within a phase, systems run in the order shown.

| Step | Phase | Work | Owner |
|---|---|---|---|
| 1 | Input | Pump platform events, update actions | Greyhound, Vizsla |
| 2 | Start | OnStart for newly enabled components | Corgi |
| 3 | Fixed, repeated 0 to N times | OnFixedUpdate, then physics step, then physics events | Corgi, Boxer |
| 4 | Update | OnUpdate | Corgi |
| 5 | Presentation | Animation, then cameras | Poodle, Dalmatian |
| 6 | Structure | Create and destroy objects, change scenes | Corgi |
| 7 | Render | Final world transforms, interpolation, drawing | Corgi, Dalmatian |

The interpolation factor is fixed once step 3 ends. Cameras in step 5 use it to follow the position that step 7 will draw (DEC-031).

## 4. Threading

The main thread runs all game logic, Lua, physics coordination, scene changes, and render submission. In M0, Box2D also uses a single worker.

From M2, Basenji's job system runs independent work such as file reading and image decoding. Jobs receive copies or immutable data, never a `World`, `GameObject`, or `Component`. Results return to the main thread at the start of step 1.

Main-thread functions begin with `MUTT_ASSERT_MAIN_THREAD()`, which is active in development builds. CI runs the tests under thread sanitizer using Clang on Linux, because MSVC does not provide it.

## 5. Conventions

### 5.1 Coordinates and units

| Topic | Rule |
|---|---|
| World axes | X right, Y up |
| World unit | One metre in physics. `pixelsPerUnit` in the project file converts image pixels; its default is 32 |
| Angles | Degrees, counterclockwise, in every registered property, scene file, and Lua call. Basenji's low-level math functions take radians |
| Screen positions | Pixels from the top left, Y down |
| Texture regions | Pixels from the top left, Y down |
| Tile cells | Column increases right, row increases up |
| Colours | `#RRGGBBAA`, sRGB, straight alpha |
| Time | Seconds. `double` for accumulated time, `float` for deltas |

### 5.2 Errors

| Situation | Response |
|---|---|
| Expected failure, such as a missing file | Return `Result<T>` with an error. The caller that can explain it logs it |
| Engine bug | `MUTT_ASSERT`: stops a development build, compiled out of release builds |
| Script error | Husky catches it, logs it, and the game continues |
| Startup failure, such as no usable GPU | Log it, show a message box, and exit with a nonzero code |

Exceptions never cross a module boundary (DEC-034). Modules that use a throwing library catch its exceptions internally.

An `Error` holds a code, a message, and a chain of context. For example: `could not load res://hero.png: file not found (requested by SpriteRenderer on "Player" in res://level1.scene)`.

### 5.3 C++ style

- C++20 with compiler extensions disabled. Warnings are errors in CI.
- Types use `PascalCase`; functions and variables use `camelCase`. Lua uses the same names. Lifecycle callbacks are spelled as in OBJ-019, for example `OnUpdate`.
- Objects have one owner. Everything else holds a handle.

## 6. Project files

A project is a folder containing `project.mutt`. Every engine JSON file starts with `format` and `version`.

```json
{
  "format": "mutt.project",
  "version": 1,
  "name": "Good Boy",
  "startScene": "res://scenes/level1.scene",
  "sections": {
    "window": { "title": "Good Boy", "width": 1280, "height": 720 },
    "time": { "fixedRate": 60, "maxFixedSteps": 8 },
    "rendering": { "pixelsPerUnit": 32, "layers": ["background", "default", "foreground"] },
    "physics": {
      "gravity": [0, -20],
      "layers": ["default", "player", "enemy"],
      "ignore": [["player", "enemy"]]
    },
    "input": { "actions": {} }
  }
}
```

M1 adds two optional entries, described in [shepherd.md §2](shepherd.md#2-projects):

- `"modules": ["my_module"]` beside `sections` lists the C++ modules a project needs.
- `"aliases": { "foe": "enemy" }` inside `rendering` or `physics` maps old layer names to current ones. An alias cannot have the name of an existing layer.

Each module reads the section named by `projectSection`. Unknown sections are kept when the file is saved, and unknown keys produce a warning, both inside a section and beside `sections`. They are ignored, so a project of a newer version still starts. An invalid value of a known key is an error.

| Section | Read by | Specified in |
|---|---|---|
| `window` | Whippet, and Shepherd when playing | §6.1 |
| `time` | Greyhound | [greyhound.md §2](greyhound.md#2-time) |
| `rendering` | Dalmatian | [dalmatian.md §3](dalmatian.md#3-drawing-order-and-batching) |
| `physics` | Boxer | [boxer.md §3](boxer.md#3-layers) |
| `input` | Vizsla | [vizsla.md §2](vizsla.md#2-actions) |
| `audio`, from M2 | Basset | [basset.md §3](basset.md#3-groups) |
| `localization`, from M3 | Papillon | [papillon.md §7.1](papillon.md#71-m3-languages) |
| `export`, from M2 | Bernard | [bernard.md §1](bernard.md#1-settings) |

### 6.1 Window settings

| Key | Default | Meaning |
|---|---|---|
| `title` | The project's `name` | Window title |
| `width`, `height` | `1280`, `720` | Size in window units, which the system scales on high-density screens |
| `resizable` | `true` | The player can resize the window |
| `fullscreen` | `false` | Borderless fullscreen on the current display |
| `vsync` | `true` | Wait for the display. If the system cannot turn it off, a warning is logged |
| `maxFps`, from M4 | `0` | The most frames per second, up to 1000, or 0 for no limit, see [greyhound.md §5.4](greyhound.md#54-m4-frame-rate) |
| `cursor`, from M3 | `visible` | `visible`, `hidden`, or `autoHide`, see [greyhound.md §5.3](greyhound.md#53-m3-window-and-cursor) |

Fitting the game to different window shapes is described in [dalmatian.md §7.5](dalmatian.md#75-m2-game-resolution). Without a resolution, the camera shows more or less of the world horizontally.

### 6.2 File types

| Extension | Content | Specified in |
|---|---|---|
| `.mutt` | Project settings | This section |
| `.scene`, `.prefab` | Objects and components | [corgi.md](corgi.md) |
| `.meta` | Asset ID and import settings | [labrador.md](labrador.md) |
| `.tileset` | Tile definitions | [dachshund.md](dachshund.md) |
| `.anim` | Animation clip | [poodle.md](poodle.md) |
| `.states` | Animation states, from M2 | [poodle.md §3.1](poodle.md#31-m2-states) |
| `.strings` | Texts of one language, from M3 | [papillon.md §7.1](papillon.md#71-m3-languages) |
| `.material` | A shader and its values, from M3 | [dalmatian.md §7.9](dalmatian.md#79-m3-custom-shaders) |
| `.hlsl`, `.hlsli` | Shaders, and code that they share, from M3 | [dalmatian.md §7.10](dalmatian.md#710-m3-shader-import) |
| `.tmj`, `.tsj` | Maps and tilesets of Tiled, which are imported, from M3 | [dachshund.md §5.7](dachshund.md#57-m3-importing-maps-from-tiled) |
| `.save` | Player's saved data, from M2 | [labrador.md §4.4](labrador.md#44-m2-save-data) |
| `.pack` | Archive of an exported game, from M2 | [bernard.md §4.2](bernard.md#42-archive-format) |

### 6.3 M2: Project identity

Two entries join `name` at the top of the project file:

- `identifier`, such as `"com.example.goodboy"`, names the player's data folder. It should never change after release, or players would lose their saves. It consists of letters, digits, dots, `-`, and `_`. If it is missing, the folder is called like the game's `name`, with `_` for characters that a folder cannot have, and export asks for it.
- `saveVersion` is a whole number, 1 by default. The game raises it when the content of its [saves](labrador.md#44-m2-save-data) changes.

## 7. Build

CMake builds everything, using version 3.25 or later and Ninja. `CMakePresets.json` defines the presets `dev`, `release`, and `debug`:

```text
cmake --preset dev
cmake --build --preset dev
ctest --preset dev
```

On Windows, run these from a Visual Studio 2022 developer prompt for x64. It puts the compiler and Visual Studio's own CMake and Ninja on the `PATH`.

Dependencies are fetched with `FetchContent`, pinned by exact version and SHA-256 hash, or by commit where no release exists. The versions below were the newest matching releases on December 22, 2026.

| Dependency | Version | From | Fixed by SRS |
|---|---|---|---|
| SDL3 | 3.4.22 | M0 | Library only |
| Box2D | 3.2.0 | M0 | Yes |
| Lua | 5.4.9 | M0 | 5.4 series |
| nlohmann/json | 3.12.0 | M0 | Library only |
| Catch2 | 3.16.1 | M0 | Library only |
| SDL_shadercross | Commit `45ffcfb83004651755c816c196666d0d7456ee63` | M0, build tool only | Library only (DEC-027) |
| Dear ImGui | 1.93.1-docking | M1 | Library only |
| SDL_mixer | 3.2.6 | M2 | Library only |
| SDL_ttf | 3.2.2 | M2 | Library only (DEC-029) |
| FreeType, for SDL_ttf | 2.13.2, commit `9973564cfa63763a3e4ac67c09147899539b1e07` | M2 | Through SDL_ttf |
| HarfBuzz, for SDL_ttf | 8.5.0, commit `564bf9818a18709776856533829c0c04950773d6` | M2 | Through SDL_ttf |

SDL_ttf needs FreeType to read fonts and HarfBuzz to shape text. Both are fetched at the commits that the submodules of this SDL_ttf release record, which are copies kept by the SDL project. Their optional libraries, for compressed and coloured fonts, are left out.

From M2, release builds use the static C++ runtime on Windows, so that players need not install it (DEC-060). Development builds use the shared one. All of these libraries and their licences are listed in `third_party/licenses.json` ([bernard.md §5](bernard.md#5-licences)).

Box2D 3.2.0 uses a C extension that MSVC only has since Visual Studio 2022 17.9. On older versions, `cmake/box2d_msvc_compat.h` replaces the one macro that needs it, without changing Box2D's source.

### 7.1 Shader compiler

The SDL_shadercross commit also fixes the versions of everything it needs, through its submodules and its download script.

The HLSL compiler (DXC) is the prebuilt v1.9.2602, fetched by SDL_shadercross's own script, which checks its SHA-256 hash. SPIRV-Cross is built on every platform, at the commit that the SPIRV-Cross submodule records. It is fetched on its own and not as a submodule, because Git's setting for long paths on Windows does not reach submodules. The tool is built once as a separate CMake project in `build/tools`, shared by every preset, and is not rebuilt when engine code changes. Setting `MUTT_SHADERCROSS` to an existing `shadercross` program skips building it.

### 7.2 Build types

| | Development | Release |
|---|---|---|
| Optimized | Yes, with debug symbols | Yes |
| Assertions, debug drawing, statistics | On | Off |
| Logging | All severities | Info and above |
| Scanning the asset folder at startup | On | Off: reads the saved index, see [labrador.md §2.1](labrador.md#21-asset-index) |

An unoptimized `Debug` type is also available for stepping through code. `MUTT_BUILD_EDITOR=OFF` leaves out Shepherd, Kelpie, Bernard, and Dear ImGui.

From M1, `cmake --install` produces a [copy of the engine](#74-installed-copy) for the CMake projects of games.

### 7.3 Continuous integration

Every change runs the following:

| Job | Windows | Linux |
|---|---|---|
| Build development and release | Yes | Yes |
| Build with the editor excluded | No | Yes |
| Run tests | Yes | Yes |
| Build and run a game with the installed copy | Yes | Yes |
| Compare reference images | Yes | Yes |
| Thread and address sanitizers | No | Yes |
| Public header check | No | Yes |
| Build the [wiki](#86-documentation) | No | Yes |
| Export two sample games and test them without build tools (M2) | Yes | Yes |

Building and testing is skipped if a change only touches files that neither the build nor a test reads, such as these specs. `cmake/needs_build.py` lists them, and everything that it does not list is built. The rules of `main` require the checks by name, so a small job then reports them as passed. Most of the wiki does not count as unused, because tests run its examples.

`ccache` keeps compiled files between runs, so only what a change affects is compiled again. All tests still run. For this, CI builds without precompiled headers, and on Windows with the debug information inside the object files. Releases do not use it and are compiled from scratch.

CI machines have no GPU, so image tests use a software renderer:

| Platform | Renderer | Backend |
|---|---|---|
| Windows | WARP, which is part of Windows | Direct3D 12 |
| Linux | Lavapipe, from Mesa | Vulkan |

SDL_GPU 3.4.22 uses the first adapter Windows reports and does not exclude software ones, so WARP is selected on a machine without a GPU. CI confirms this in every run: it prints the adapter, which is "Microsoft Basic Render Driver" on Windows, and checks a pixel that it drew.

Performance benchmarks run by hand on the reference machine because shared CI timing is unreliable.

### 7.4 Installed copy

```text
cmake --install build/dev --prefix <folder>
```

A game's own CMake project then finds the engine with `find_package(Mutt)`, if `CMAKE_PREFIX_PATH` names the folder, and uses `mutt_add_game` as shown in [shepherd.md §2.3](shepherd.md#23-projects-with-c-modules).

| Folder | Content |
|---|---|
| `bin` | Whippet, Shepherd, and Bernard. From M3 also `shadercross`, which compiles the shaders of games ([dalmatian.md §7.10](dalmatian.md#710-m3-shader-import)), and from M4 [`mutt_mcp`](kelpie.md) |
| `include` | The public headers. Third-party headers are not included, because public headers never need them. The only exception is Dear ImGui, in a folder of its own, for the [controls that a game adds to its editor](shepherd.md#93-m2-custom-property-controls) |
| `lib` | Every module and the third-party libraries, as static libraries |
| `lib/cmake/Mutt` | The CMake package |
| `share/mutt` | What `mutt_add_game` makes programs from |
| `licenses` | The licences of the engine and of the third-party libraries in it |

- Copies of several build types can share one folder. The libraries and programs of `release` and `debug` go into folders with these names inside `lib` and `bin`.
- A game must have the same build type as the engine, because assertions and debug tools change the headers. If the copy lacks the build type or was made with another compiler, configuring the game stops and says so. A game should always name its build type, because CMake chooses `Debug` on Windows if it does not.
- Before version 1.0, a game accepts only the same minor version.
- The copy can be moved.
- On Windows, `bin` also has the files of the C++ runtime that its programs need.
- The component `tools`, with `cmake --install build/dev --component tools`, is only what people need who make games without C++: `Mutt`, which [opens the editor](shepherd.md#1-structure), the programs, the samples, and the licences.
- A test in every build installs the engine, builds `samples/cpp_module` as a project of its own against the copy, and runs it. Builds with sanitizers leave it out.

### 7.5 Versions and releases

The engine follows [Semantic Versioning](https://semver.org) (BLD-009, DEC-091). The version is in one place, the `project` command in `CMakeLists.txt`. The start screen of the editor, both logs, and `mutt_mcp` show it.

| Part | Raised when |
|---|---|
| Major | An existing game has to be changed: Lua, C++, options of programs, or a file that is no longer read |
| Minor | Something is added, and existing games go on working |
| Patch | Only mistakes are corrected |

- Before 1.0.0, a minor version may do what a major one does later. The notes of the release then say what to change.
- Files of older versions are [converted when they are loaded](collie.md#53-m2-migrations). That alone is no reason for a major version. Files of newer versions are refused.
- `v0.2.0-beta.1` is a version to try out. `CMakeLists.txt` then says `0.2.0`.

**Downloads (BLD-008, DEC-092).** The workflow `release.yml` builds them on both systems, tries them without the build folder, and publishes them on GitHub:

| File | Content |
|---|---|
| `mutt-windows-x64.zip`, `mutt-linux-x64.tar.gz` | The component `tools` of the development build, and the player of the release build for exporting |
| `mutt-cpp-windows-x64.zip`, `mutt-cpp-linux-x64.tar.gz` | The whole copy of both builds, for games with C++ code |
| `SHA256SUMS.txt` | Checksums |

The names have no version, so `https://github.com/Thfona/mutt-engine/releases/latest/download/<file>` always leads to the newest one.

To make a release:

1. Raise the version in `CMakeLists.txt` in a pull request, if it was released already, and merge it.
2. On GitHub, choose **Actions > Release > Run workflow**, mark **Publish**, and start it.

The workflow makes the tag and the release at the end, so the latest release always has its files. Pushing a tag such as `v0.1.0`, or creating a release on the website, works as well. In the second case the files arrive later. A tag that does not fit the version in `CMakeLists.txt`, and a commit that is not on `main`, are refused.

Without **Publish**, the workflow only makes the downloads, and keeps them with the run. It also does this for pull requests that change how downloads are made.

Programs for Windows are not signed, so Windows warns about them. This is the same decision as for games (DEC-066).

## 8. Build order

### 8.1 M0

Each stage leaves something that runs. Modules within a stage can be built in parallel.

| Stage | Modules | Result |
|---|---|---|
| 1 | CMake, CI, Catch2, Basenji, Beagle, the shader compiler | Tests run on every platform; a test shader compiles to DXIL and SPIR-V, and a small SDL program opens a GPU device in CI |
| 2 | Newfoundland, Collie | A window opens; registered values survive a JSON round trip |
| 3 | Labrador, then Corgi, then Greyhound, with Terrier's headless engine | A scene loads and runs its lifecycle without a window |
| 4 | Dalmatian, Boxer, Vizsla, Husky | A scripted sprite moves, collides, and responds to input |
| 5 | Dachshund, Poodle, Whippet | The sample platformer: the M0 exit test |

Some M0 rules exist only because later milestones depend on them, so nothing in M0 fails if they are missed. They are in [§2.3](#23-edit-mode), [dalmatian.md §1](dalmatian.md#1-layers-of-the-design), [dachshund.md §3](dachshund.md#3-drawing), and [corgi.md §1](corgi.md#1-object-model).

Two parts carry the most risk and deserve an early prototype: compiling HLSL for both platforms, and the character controller moving over tiles.

### 8.2 M1

| Stage | Work | Result |
|---|---|---|
| 1 | Edit mode, reparenting, component requirements, new Collie attributes, `mutt_shepherd` with documents, commands, and history | Scripted edits can be undone and redone without a window |
| 2 | Dear ImGui, start screen, Scene view, Hierarchy, Inspector, saving | A simple scene is built by hand and runs in Whippet |
| 3 | Play mode, Log, script properties, hot reload | Scripts are edited and tested without leaving the editor |
| 4 | Import settings, reimport, Assets panel, texture packing, project settings | A project is managed entirely in the editor |
| 5 | Tile painting, tileset and animation editing, physics materials, Stats | The sample level is built in the editor |
| 6 | Installed engine package, `mutt_add_game`, tutorial | The M1 exit test |

Undo is built first on purpose. Adding it after the panels exist would mean rewriting every one of them.

### 8.3 M2

| Stage | Work | Result |
|---|---|---|
| 1 | Job system, background loading, prefabs and persistent objects, migrations | Large scenes load without a pause |
| 2 | Slopes, one-way and moving platforms, slope tiles, large tilemaps. Prototype both kinds of platform first | Platformer movement is complete |
| 3 | Resolution modes, camera controls, text | The same scene looks right in every window shape |
| 4 | Input contexts, rebinding, gamepad connection, focus, UI | Menus work with mouse and gamepad |
| 5 | Audio, coroutines, animation states and events, saves | All parts of the sample game exist |
| 6 | Prefab editing, crash recovery, custom controls, UI editing, profiling | The sample game is built in the editor |
| 7 | Archives, export, licences, user manual | The M2 exit test |

### 8.4 M3

| Stage | Work | Result |
|---|---|---|
| 1 | Several loaded scenes, nested prefabs, and both in the editor. Drop to ground. Hiding the cursor and switching to the full screen | Larger games can be put together from parts |
| 2 | Vertical sorting, flipped tiles, combined tilesets, Tiled import | A map from Tiled is a level of the game |
| 3 | Pathfinding, positional audio | Characters find their way, and are heard |
| 4 | Shader import, materials, full-screen effects, particles, lighting. Compile a shader from the editor on both systems first | The night looks like one |
| 5 | Languages, text field | The game can be played in two languages |
| 6 | Night Watch, new pages of the manual | The M3 exit test |

### 8.5 M4

| Stage | Work | Result |
|---|---|---|
| 1 | Protocol, `mutt_mcp`, the tools that learn and look, documentation. Connect a real client to a prototype on both systems first | An assistant can answer questions about a project |
| 2 | Editing, undo, limits, read-only option | It can change a project safely |
| 3 | Running games, input, pictures | It can see whether its change works |
| 4 | Games with C++ modules, a page in the manual | The M4 exit test |

### 8.6 Documentation

NFR-009 asks for documentation of the engine, editor, scripting, and architecture. Each fact has one home, and other places link to it:

| Part | Location | For | Source |
|---|---|---|---|
| Wiki | `docs/wiki/` | People who make games | See below |
| README | `README.md` | People who build or change the engine | Written by hand |
| READMEs of modules and samples | `modules/<breed>/README.md`, `samples/<name>/README.md` | Somebody who opens this folder | Written by hand. Short, with links to the spec and the wiki |
| Specs and SRS | `docs/specs/`, `docs/2D_Game_Engine_SRS.md` | People who change the engine | Written by hand. They are the last word on what the engine should do |

**The wiki** is a website (DEC-090), <https://thfona.github.io/mutt-engine/>, that [Zensical](https://zensical.org) makes from Markdown. The same files can be read on GitHub.

| Folder of `docs/wiki/` | Content |
|---|---|
| The folder itself | The first page, how to install the engine, and the samples |
| `tutorial/` | Your first game |
| `manual/` | One page per topic, such as sprites, physics, and exporting, and one for questions that come up |
| `reference/` | Tables to look things up: Lua, project settings, file types, and programs. `lua.md` is generated from Collie's registry |
| `internals/` | How the engine works, for the curious and for authors of C++ modules. It explains the ideas, and links to the specs for the details |

- `zensical.toml` has the settings and the order of the pages. `docs/requirements.txt` pins the version.
- The site is built for every change. A link to a page or heading that does not exist is an error. The workflow `wiki.yml` does this, and publishes the site when `main` changes. The site therefore describes `main`, which can be ahead of the last release.
- Fonts come from the system of the reader. Two things come from other servers: the number of stars from GitHub, and on pages with a diagram the program that draws it.
- A change that people who make games will notice also updates the wiki.
- Files outside of `docs/wiki/` are linked with their address on GitHub, because they are not on the site.
- A test runs every Lua example in the manual, so none can become outdated. Each example is a complete script that runs inside the first level of `samples/good_boy`, whose assets it uses.
- `manual/` and `reference/` are also built into [`mutt_mcp`](kelpie.md#31-learning), for assistants. Their pages need names that differ from each other, and that are words without hyphens.

## 9. Requirements owned

| Requirement | Where |
|---|---|
| SER-001 | §7.3, checked by the M0 sample |
| SER-003 | §2: features are optional modules, checked by the M3 samples |
| TEC-001 | §1 |
| TEC-005 | §7 |
| TEC-006 | §5.3 |
| TEC-008 | §7 |
| ARC-001 | §1 |
| ARC-003 | §1.1 |
| ARC-004 | §1.3 |
| BLD-001 | §7.2 |
| BLD-002 | §7.2 |
| BLD-006 | §7.3 |
| BLD-008 | §7.5 |
| BLD-009 | §7.5 |
| TST-003 | §7.3 |
| NFR-001 | §1.2: each module has its own test target |
| NFR-002 | §2 |
| NFR-009 | §8.6 |
