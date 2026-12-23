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
