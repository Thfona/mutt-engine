# Inside the engine

These pages explain how Mutt works. You do not need them to make a game. They help if you want to know why something behaves as it does, or if you write [C++ modules](../manual/cpp.md).

They give the ideas. The [specifications](https://github.com/Thfona/mutt-engine/blob/main/docs/specs/README.md) have every detail, and say why it was decided that way.

| Page | Answers |
|---|---|
| [A frame](frame.md) | What happens in which order? Why are there two kinds of update? |
| [Objects and components](objects.md) | What is a scene made of? How long does an object live? |
| [Assets and files](assets.md) | How does the engine find files? What is in an exported game? |
| [Modules](modules.md) | What are the parts of the engine, and why are they called after dogs? |

## The big picture

```mermaid
graph TD
  Editor[Editor] --> Engine
  Player[Player program] --> Engine
  Assistants[Access for assistants] --> Engine
  Engine --> World1[World: a running game]
  Engine --> World2[World: the scene in the editor]
  World1 --> Objects[Objects with components]
  World1 --> Systems[Systems: physics, drawing, sound, ...]
  World1 --> Lua[Lua with the scripts]
```

**One engine, several programs.** The editor, the program that runs games, and the one for assistants all use the same engine. A game therefore behaves the same in the editor and after the export.

**A world is one running game.** It has its own objects, physics, and Lua. The engine can have several worlds, and none of them knows about the others. The editor uses this: the scene that you edit is one world, and pressing F5 loads a copy of it into a second one. This is why nothing that happens while playing can damage your scene.

**Everything is described once.** Each component tells the engine the names, types, and limits of its properties. The Inspector, the scene files, Lua, and the assistants all use this one description. A component of your own therefore appears everywhere at once.

**Third-party libraries stay inside.** Mutt uses SDL for windows and graphics, Box2D for physics, Lua for scripts, and a few more. None of them can be seen from the outside, so one can be replaced without changing games.

## How the engine keeps going

- **A mistake in a script** ends only the function that made it. It is written to the log, and everything else goes on.
- **A missing file** is replaced by something that is easy to notice, such as a magenta checkerboard for an image.
- **An object that is gone** is recognized. Scripts and components keep a ticket for an object and not its place in memory, and the engine checks the ticket at each use.
- **Files are saved whole.** A new version is written next to the old one, and then takes its place. A crash while saving leaves the old file.

## Development and release builds

The programs exist in two kinds. **Development builds** check a lot while they run, and have debug drawing and statistics. The editor and everything that you try there use them. **Release builds** leave this out and are faster. An exported game is one.
