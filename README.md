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
- **Linux:** install the packages listed under `LINUX_PACKAGES` in [ci.yml](.github/workflows/ci.yml).

The first configure also builds the shader compiler, which takes a few minutes. The `release` preset builds without development features, and `debug` builds without optimization.

## Playing the sample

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

`samples/cpp_module` shows how a game adds its own component in C++. The [Lua reference](docs/reference/lua.md) lists everything that scripts can use.
