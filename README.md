# Mutt Engine

A general-purpose 2D game engine for Windows and Linux, written in C++20 with Lua scripting.

The engine is being built milestone by milestone. See the [requirements](docs/2D_Game_Engine_SRS.md), the [specifications](docs/specs/README.md), and the [build order](docs/specs/mutt.md#8-build-order).

## Building

You need CMake 3.25 or later, Ninja, Git, and a C++20 compiler. Everything else is downloaded at a pinned version.

```text
cmake --preset dev
cmake --build --preset dev
ctest --preset dev
```

- **Windows:** run these from the *x64 Native Tools Command Prompt for VS 2022*, which provides CMake, Ninja, and the compiler.
- **Linux:** install the packages listed under `LINUX_PACKAGES` in [action.yml](.github/actions/set-up/action.yml).

The first configure also builds the shader compiler, which takes a few minutes. The `release` preset builds without development features, and `debug` builds without optimization.

In Visual Studio Code, open this folder and install the recommended extensions. Choose the `dev` preset, then press F5 to debug the editor, a sample, or a test program.

## Making a game

The [wiki](https://thfona.github.io/mutt-engine/) explains how to use the engine. [Your first game](https://thfona.github.io/mutt-engine/tutorial/first-game/) is a tutorial that takes about 30 minutes. It begins with an empty project in the editor and ends with a character that runs and jumps. The [manual](https://thfona.github.io/mutt-engine/manual/) has a page for each topic, and the [Lua reference](https://thfona.github.io/mutt-engine/reference/lua/) lists everything that scripts can use.

A game with its own C++ code is a separate CMake project that uses an installed copy of the engine:

```text
cmake --install build/dev --prefix <folder>
cmake -S samples/cpp_module -B build/game -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_PREFIX_PATH=<folder>
cmake --build build/game
```

The second and third command build `samples/cpp_module`, which is such a project. Its `CMakeLists.txt` is all it needs to build the game and an editor that knows its components.

## Playing the samples

```text
build/dev/modules/whippet/whippet --project samples/good_boy
```

Good Boy has three levels, menus, music, and saves. Its options show the keys, and can change them.

```text
build/dev/modules/whippet/whippet --project samples/night_watch
```

Night Watch is seen from above. Lead five lost sheep home through a dark forest, and bark at wolves. Move with WASD, the arrow keys, or the left stick, and bark with Space or the south button.

```text
build/dev/modules/whippet/whippet --project samples/platformer
```

Help the dog find its doghouse, and collect coins on the way. Go into the doghouse at home to play again.

| | Keyboard | Gamepad |
|---|---|---|
| Move | A and D, or the arrow keys | Left stick or D-pad |
| Jump | Space, W, or Up | South button (A or Cross) |
| Start over | R | Start |
| Quit | Escape | Back |
| Show colliders, in development builds | F3 | |
