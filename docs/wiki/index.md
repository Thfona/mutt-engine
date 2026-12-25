# Mutt

Mutt is a free 2D game engine for Windows and Linux. You build levels in a visual editor, write the rules of the game in Lua, and export a folder that players can start without installing anything.

[Install Mutt](install.md){ .md-button .md-button--primary }
[Make your first game](tutorial/first-game.md){ .md-button }

![A dog in front of its house at night, in the sample game Night Watch](images/night_watch.png)

## What is in it

| | |
|---|---|
| **Editor** | Scenes, prefabs, tilemaps, animations, and menus, with undo for everything. Press F5 to play, and change scripts while the game runs |
| **Scripting** | Lua 5.4, with events, tasks that can wait, and properties that appear in the editor |
| **Pictures** | Sprites, text, particles, lights, your own shaders, and effects for the whole screen |
| **Worlds** | Physics, characters that walk on slopes and moving platforms, tilemaps, maps from Tiled, and pathfinding |
| **The rest of a game** | Menus for mouse and gamepad, keys that players can change, sound, music, saves, and several languages |
| **Export** | One folder for Windows or Linux, with everything that players need |
| **More, if you want it** | Components in C++, and access for AI assistants |

Mutt makes 2D games of any kind. It does not make 3D games, and has no networking for multiplayer games. It has no tools for drawing art or composing music: you make those in other programs, and add the files to your project.

## Where to go

| You want to | Read |
|---|---|
| Start | [Install Mutt](install.md), then [your first game](tutorial/first-game.md). It takes about half an hour |
| See finished games | [The samples](samples.md) |
| Learn about one topic | [The manual](manual/README.md) |
| Look up a function, a setting, or a file | [Lua](reference/lua.md), [project settings](reference/settings.md), [file types](reference/files.md), and [programs](reference/programs.md) |
| Fix something | [When something goes wrong](manual/problems.md) |
| Know how it works inside | [Inside the engine](internals/README.md) |
| Change the engine itself | [The repository](https://github.com/Thfona/mutt-engine) |

Mutt is open source under the [MIT License](https://github.com/Thfona/mutt-engine/blob/main/LICENSE). Your games belong to you, and you can sell them. An export contains a folder with the licences of the libraries in the engine, which has to stay with the game.
