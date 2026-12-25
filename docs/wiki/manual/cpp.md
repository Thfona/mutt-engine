# C++ modules

Most games need only Lua. C++ is worth it for work that is too slow in Lua, or to use another library. [`samples/cpp_module`](https://github.com/Thfona/mutt-engine/tree/main/samples/cpp_module) is a complete example.

A module adds component types. They appear in the Inspector, in scene files, and in Lua like those of the engine.

1. [Download](../install.md#download) the engine for C++, or build it yourself and copy all of it with `cmake --install build/dev --prefix <folder>`. Name its folder when you configure your game, with `-DCMAKE_PREFIX_PATH=<folder>`. The downloads need the compiler that made them: Visual Studio 2022 in its latest version, or GCC 13.
2. Write a `CMakeLists.txt` with `find_package(Mutt REQUIRED)` and `mutt_add_game(my_game MODULES my_module)`. This builds `my_game`, which runs the game, and `my_game_editor`, which is the editor together with your components. A third program, `my_game_mcp`, is for [AI assistants](assistants.md).
3. Derive a class from `mutt::corgi::Component`, and describe its properties and methods in a function for the type registry. Copy the one of the sample to begin with.

Open the project with its own editor. The ordinary editor shows components that it does not know, and keeps their values, but it cannot play such a project.

[Inside the engine](../internals/README.md) explains worlds, components, and the order of a frame, which helps when you write one.

**Exporting.** Players get a release build, which is made in a build folder of its own. If it is missing or older than your code, the export names the commands that build it.
