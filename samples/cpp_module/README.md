# C++ module

A wheel that turns. The smallest game with a component that is written in C++.

Look here for everything that such a game needs: a component with properties and methods, an event, a control of its own for the Inspector, and a CMake file.

## Try it

It is built together with the engine:

```text
build/dev/samples/cpp_module/cpp_module --project samples/cpp_module/game
build/dev/samples/cpp_module/cpp_module_editor --project samples/cpp_module/game
```

The first one runs the game, which ends after three turns. The second one is the editor, which knows the new component. The ordinary editor shows it as unknown, and cannot play the game.

As a project of its own, it needs a [downloaded or installed copy of the engine for C++](https://thfona.github.io/mutt-engine/install/):

```text
cmake -S samples/cpp_module -B build/game -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_PREFIX_PATH=<folder of the engine>
cmake --build build/game
```

## How it is made

| Place | Contents |
|---|---|
| `CMakeLists.txt` | Two libraries, and `mutt_add_game`, which makes the programs |
| `src/spinner.h`, `spinner.cpp` | The component `Spinner`, its event, and the module that describes them |
| `editor/spinner_editor.cpp` | The control for the speed in the Inspector. Players do not get it |
| `game` | The project, with a scene and a script that uses the component |

To begin your own, copy this folder and change the names.

## More

- [C++ modules](https://thfona.github.io/mutt-engine/manual/cpp/), in the wiki
- [Corgi](../../modules/corgi/README.md), which defines components and modules
