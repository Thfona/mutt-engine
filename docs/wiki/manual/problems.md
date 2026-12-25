# When something goes wrong

Look at the **Log** panel first. It says what happened, and mostly where. Outside of the editor, the same messages are in [a file](../reference/files.md#folders-outside-of-the-project).

## The editor or a game does not start

| Message or sign | What to do |
|---|---|
| There is no usable graphics card | Update the graphics driver. Mutt needs Direct3D 12 or Vulkan. `--gpu vulkan` or `--gpu d3d12` tries one of them |
| Windows warns about an unknown publisher | The program is not signed. Choose **More info**, and then **Run anyway**, if it comes from a place that you trust |
| The project is open elsewhere | Another copy of the editor has it open. Close one of them, or both could overwrite each other's work |
| The project needs a module | It has [C++ code](cpp.md). Open it with its own editor |

## The game does not do what I want

| Problem | Often the reason |
|---|---|
| Keys do nothing | Click into the Game panel. Then check that the action has the same name in the script and in the project settings |
| A script does nothing | It is not on an object, or it has a mistake that the Log shows. Its last line must return the table |
| A character falls through the ground | The tiles are not solid. Click them on the page **Tileset** of the Tiles panel. Show **Collider outlines** in the Scene view to see what is solid |
| A character does not collide with something | Their collision layers ignore each other in **Project settings > Physics** |
| Something moves faster on another computer | A speed in `OnUpdate` is not multiplied by `dt` |
| A jump is sometimes missed, or happens twice | Ask `Input.wasPressed` in `OnUpdate` or `OnFixedUpdate`, and not in both |
| An object cannot be seen | It is behind something, so check its layer and order. Or there is a light in the scene that does not reach it |
| An image is a magenta checkerboard | The file is missing. Magenta without a pattern is a mistake in a [shader](shaders.md#when-something-is-wrong) |
| An image is blurred | Choose **nearest** as its filter |
| Changes are gone after playing | They were made while the game was running. Stop it first |

## Messages from scripts

| Message | Meaning |
|---|---|
| A global variable cannot be created | `local` is missing, or a name is misspelled |
| An object is no longer valid | It was destroyed. Ask `isValid()` before using an object that you have kept |
| `Vec2` cannot be changed | Assign a new one: `self.transform.position = Vec2(5, 2)` |
| A script took too long | A loop never ends. The time that is allowed is in **Edit > Preferences...** |

## The finished game differs from the one in the editor

- **Something is missing.** A script puts its path together from parts, so the export does not know about it. [Add it to the export](exporting.md#which-assets-are-included).
- **It works on Windows, but not on Linux.** A script writes a path with other upper and lower case than the file has. The Log of the editor reports this on every system.
- **Saves are gone.** The identifier of the project has changed.

## Reporting a mistake in the engine

Open an [issue](https://github.com/Thfona/mutt-engine/issues). Say what you did, what you expected, and what happened, and add the log and the version of the engine. A small project that shows the problem helps most.
