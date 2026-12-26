# Assets and files

An asset is a file that the engine can load, such as an image, a sound, a scene, or a script.

## IDs

A small `.meta` file next to each asset has its ID and import settings. Scenes store the ID together with the path. If you rename `dog.png` and its `.meta` file, every scene still finds it.

This is also why `.meta` files belong into version control. Without them, each computer would make up IDs of its own.

## The index

The index is a list of all assets with their ID, path, and settings. The editor and development builds make it when they open a project, by looking through the folder. Release builds only read it from `.mutt-cache`, which is faster. If you use a release build on a project folder, make the index first with [`whippet --build-index`](../reference/programs.md#whippet).

## Loading and unloading

An asset is loaded when something needs it for the first time, and everyone shares it. When the scene changes, the engine loads the new one first, and then removes what nothing uses any more. Two levels with the same images do not load them twice.

`Scene.loadAsync` reads files and unpacks images in the background, while the game goes on.

**Small images share a texture.** The engine puts them together on larger ones, because the graphics card draws many sprites from one texture in a single step. You do not have to make sheets for speed.

## While you work

The editor looks for changed files once a second. A saved image, script, or shader is used at once, also in a running game. If a new version of a script or shader has a mistake, the old one stays in use until you correct it.

## An exported game

```text
good-boy/
├── good-boy        the player program, renamed
├── game.pack       all assets and the index
├── good-boy.png    the icon, only on Linux
└── licenses/
```

`game.pack` contains the files one after another, and a list of where each of them is. They are not compressed again, because images and sounds already are. They are not encrypted either: the key would have to be in the game, where anybody could find it.

Shaders are compiled during the export, so players need no compiler. The [manual](../manual/exporting.md) says which assets are included.

The details are in the specifications of [assets](https://github.com/Thfona/mutt-engine/blob/main/docs/specs/labrador.md) and of the [export](https://github.com/Thfona/mutt-engine/blob/main/docs/specs/bernard.md).
