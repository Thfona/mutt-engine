# Shepherd: Editor

| | |
|---|---|
| Target | `mutt_shepherd` (library) and `shepherd` (program) |
| First needed | M1 |
| Depends on | all runtime modules, Bernard |
| Third-party | Dear ImGui with docking (private) |

Shepherd is the visual editor. This spec covers M1 to M3 in detail and serves as the Editor Workflow Specification that the SRS asks for. Bernard is only needed from M2.

## 1. Structure

| Part | Contents | Uses Dear ImGui |
|---|---|---|
| `mutt_shepherd` | Documents, commands, selection, clipboard, handles, snapping, tile tools, project handling, the running game | No |
| `mutt_shepherd_ui` | Panels, menus, shortcuts, and the main loop, which `runEditor` starts | Yes |
| `shepherd` | A `main` that calls `runEditor` | No |
| `Mutt` | Opens the editor from the top of the engine's folder | No |

All editing logic is in the first library, so tests can perform real edits without a window. Panels only show state and send commands.

Shepherd uses the public API of the runtime modules and the same serializer. It has no private scene format, so a saved scene loads in Whippet unchanged.

Dear ImGui draws through its official SDL3 and SDL_GPU backends. Panels dock inside the main window and cannot be dragged out into separate windows in M1 (DEC-047).

The interface uses the Anta font (SIL Open Font License 1.1). Characters that it lacks come from Dear ImGui's own font, and then from a font of the system. The font is shared with [Dalmatian](dalmatian.md#73-m2-text), and is built into the program from `modules/dalmatian/resources`. The icon comes from `modules/shepherd/resources`. Small sizes of the icon have thicker lines, so that the logo can still be recognized.

On Windows, `Mutt` is a tiny program that starts `bin/shepherd.exe`. A shortcut would hold the whole path, and break when the folder is moved. It uses the system directly instead of Newfoundland, so that it needs no other file. With options, it waits for the editor and returns its exit code. On Linux, `Mutt` is a relative link. The build folder has both as well.

### 1.1 Edit worlds

The open scene is held in a `World` created in edit mode (DEC-042):

- No game code runs. Lifecycle callbacks are never called and scripts are not started.
- Only systems that declare `runsInEditMode` run. These resolve transforms and draw.
- Physics is not simulated. Collider outlines are drawn from component properties.

[mutt.md §2.3](mutt.md#23-edit-mode) defines this mode, because built-in components must support it from M0.

## 2. Projects

### 2.1 Start screen

Shepherd opens to a list of recent projects, with buttons to create or open one. A right click removes a project from the list, but does not delete it. `shepherd --project <folder>` skips it. It also shows the [version](mutt.md#75-versions-and-releases) of the engine.

On Windows, the editor does not open a console window. It still writes to the console it was started from, and to `logs/editor.log` in its [folder](newfoundland.md).

**New project** asks for a name and folder, and refuses a folder that is not empty. It creates:

```text
project.mutt
.gitignore              ignores .mutt-cache/
scenes/main.scene       one camera
scripts/
```

The last open scene, viewport position, and panel state are remembered per project in `.mutt-cache/editor.json`. Recent projects, preferences, and the panel layout are stored in the user's data folder. **Window > Reset layout** restores the default.

If another copy of Shepherd has the project open, a warning is shown before continuing. Each copy holds a lock on `.mutt-cache/editor.lock`, which the system releases even after a crash.

### 2.2 Project settings

One window has a page for each section of `project.mutt`:

| Page | Special controls |
|---|---|
| Project | Name and first scene |
| Window, Time | Ordinary property controls |
| Rendering | Drawing layers, reordered by dragging, and from M3 which of them are [sorted by height](dalmatian.md#77-m3-vertical-sorting) |
| Resolution | The [reference size](dalmatian.md#75-m2-game-resolution) and mode, which can be switched off (M2) |
| Physics | Gravity, collision layers, and a grid showing which layers interact |
| Input | Actions and bindings. **Press a key** records the next key, mouse button, or gamepad input |

Changes are saved at once, undoable, and apply the next time the game is played. Settings that a module refuses change nothing, and the reason is shown.

**Renaming a layer** would break every scene that uses the old name. The project file therefore keeps the old name as an alias, which is still accepted when loading. A scene switches to the new name when next saved (DEC-048). A layer gets its new name when the user leaves the text field, not while typing.

### 2.3 Projects with C++ modules

C++ modules are linked at build time (DEC-036), so the standard editor cannot load them. The game's own CMake project builds an editor that can (DEC-038):

```cmake
find_package(Mutt REQUIRED)          # an installed copy of the engine

add_library(my_module STATIC src/my_module.cpp)
target_link_libraries(my_module PUBLIC mutt::engine)

mutt_add_game(my_game MODULES my_module)
```

One source file of the library says which class is the module, outside of any namespace. The first name is the one of the library:

```cpp
MUTT_GAME_MODULE(my_module, my_game::MyModule);
```

This creates `my_game`, which is Whippet with the module, `my_game_editor`, which is Shepherd with the module, and from M4 `my_game_mcp`, which gives [AI assistants](kelpie.md) access. If the copy of the engine was built without the editor, only the first is created. The copy is described in [mutt.md §7.4](mutt.md#74-installed-copy).

`project.mutt` lists its modules as `"modules": ["my_module"]`, with the names that `Module::name()` returns. If an editor without them opens the project, a banner names the missing modules. Their components appear as unknown, cannot be edited, and are kept unchanged when the scene is saved. Play is disabled.

## 3. Editing model

### 3.1 Scene document

One scene is open at a time (DEC-037). Opening another asks to save unsaved changes first: Save, Discard, or Cancel. Quitting does the same.

- Saving is atomic, through Newfoundland.
- If the scene file changes on disk, Shepherd asks whether to reload it or keep the open version.
- A scene that fails to load is not opened. The reason is shown, and the current scene stays open.

Objects are tracked by file ID, not handle. An object that is deleted and restored by undo gets a new handle, but it keeps its file ID, so the selection and references still find it.

### 3.2 Commands

Every change goes through a command. A command contains one or more patches, each with the state before and after:

| Patch | Stores |
|---|---|
| Object | File ID, parent, position among siblings, and the object's serialized data. Either side may be empty, for creation and deletion |
| Tiles | The changed cells only, with old and new tile numbers |
| Asset settings | The text of a `.meta`, `.tileset`, `.anim`, or `project.mutt` file |
| File | A move or rename in the project folder. Creating and importing move something out of the trash folder, and deleting moves it there |

```cpp
CommandScope edit(document, "Move Player");
edit.object(id).set("transform.position", Vec2{4, 2});
MUTT_TRY(edit.commit());          // without this, the changes are rolled back
```

A mistake, such as a value of the wrong type or removing a component that another one needs, is remembered by the scope. `commit` then rolls everything back and returns the error.

- Undo applies the "before" states in reverse order, and redo applies the "after" states. Both restore exact data, so the saved scene matches byte for byte.
- A continuous action, such as dragging a handle, moving a slider, or painting a stroke, is one command. Escape cancels it while it is in progress.
- Deleting an object also clears references to it from other objects, as part of the same command. Undo restores both.
- Only one scope can be open at a time, and undo waits until it is finished.
- An object that only moves up or down because a sibling came or went gets no patch. Applying a command first takes all of its objects out of the tree and then inserts them from first to last, so every object ends in its exact place.
- Objects and components that still exist are changed, not replaced, and only properties that differ are set.
- New and pasted objects receive their file IDs when the command is first made, so redo produces the same IDs.

### 3.3 History

There is one history for the project, holding up to 500 commands or 256 MB, whichever is reached first. The Edit menu names the next action, such as "Undo Move Player". Opening another scene clears the history, after unsaved changes are dealt with (DEC-046).

The scene is marked as changed whenever its position in the history differs from the last save. Undoing back to that point clears the mark.

Asset settings and files are changed on disk as soon as a command is made, and undo changes them back. Scenes are saved only when asked, so a command that only touches files does not mark the scene as changed. It can also be undone while a game runs.

A command that changes files is all or nothing. If another program has moved or changed one of its files since, undo reports this, changes nothing, and forgets the command. Undo therefore never loses the work of another program. Undoing the creation of a file moves it to the trash with everything that was written into it.

## 4. Panels

Default layout:

```text
┌───────────┬──────────────────────────────┬───────────┐
│ Hierarchy │  Scene | Game                │ Inspector │
│           │                              │ | Tiles   │
│           │                              │           │
├───────────┴──────────────────────────────┤           │
│  Assets | Log | Animation | Stats        │           │
└──────────────────────────────────────────┴───────────┘
```

### 4.1 Scene view

Shows the scene through an editor camera that is not part of the scene.

| Action | Input |
|---|---|
| Pan | Middle mouse button, or Space and left button |
| Zoom | Wheel, centred on the pointer |
| Select | Click. Clicking again in the same place selects the next object underneath |
| Add or remove from selection | Shift and click |
| Box select | Drag from an empty area |
| Frame the selection | F |

- Clicking tests the drawn shape of sprites and tilemaps, from front to back. Transparent pixels inside a sprite still count.
- Active objects with nothing to draw, such as cameras and triggers, show an icon that can be clicked. Icons are in front of everything else.
- The grid, icons, and collider outlines can be switched on and off.
- The selected camera's visible area is outlined.
- Dropping an image creates an object with a `SpriteRenderer`. Other assets can be dropped where they make sense.

### 4.2 Transform handles

| Tool | Key | Handles |
|---|---|---|
| Select | Q | None |
| Move | W | X axis, Y axis, and free movement |
| Rotate | E | Ring |
| Scale | R | X axis, Y axis, and both together |

- Handles follow either the world axes or the object's own axes. Scaling always uses the object's axes.
- With several objects selected, the handles sit at the centre of the selection, and objects move, turn, and spread around that point.
- If a parent and its child are both selected, only the parent is changed, so the child does not move twice.

**Snapping** has separate settings for the grid (0.5 units), rotation (15°), and scale (0.1). A toolbar button switches it on, and holding Ctrl reverses it for the current drag.

With snapping, the most recently selected object's world position is rounded to a multiple of the grid size, and other selected objects keep their distance from it. The rounded value itself is stored, not a sum of small steps, so objects land exactly on the grid.

- Along one axis of the world, only that coordinate is rounded. Along a slanted axis, the distance is rounded instead.
- Rotation and scale are rounded for the most recently selected object, and the others change by the same amount. Scale never becomes 0.

### 4.3 Hierarchy

A tree of all objects in the scene.

- Create, rename (F2), duplicate, copy, paste, and delete, from a menu or by shortcut.
- Dragging reparents or reorders. The world transform is kept, or the local one if Alt is held.
- Search filters by name and shows the parents of each match.
- Inactive objects are dimmed. Objects with a missing asset or unknown component show a warning icon.

### 4.4 Inspector

Shows the selected objects' name, active state, `runWhilePaused`, transform, and components. It is built entirely from Collie's metadata, so new C++ components and Lua scripts appear without any editor code.

| Property type | Control |
|---|---|
| `bool` | Checkbox |
| Integers and floats | Number field that can be dragged, or a slider if both limits are set and at most 1,000 apart |
| `string` | Text field, or a list if the property has `choices` |
| `Vec2`, `Rect` | Number fields |
| `Color` | Colour picker with alpha |
| Enum | List |
| Struct | Foldable group |
| Array | List with add, remove, and reorder |
| Asset | Name and preview, a picker filtered by type, and a drop target |
| Object or component | Name, a picker, and a drop target. Only objects in the same scene |

- A property that differs from its default is shown in bold, with a button to reset it.
- Values out of range are clamped when entered, by the same setter used when loading.
- With several objects selected, only components they all have are shown. Differing values show as mixed, and editing one sets it on every object.
- **Add component** lists types by category with a search box, together with the project's scripts. Missing requirements are added too, and shown in the result.
- Removing a component that another needs is refused, naming the component that needs it.

Custom controls for special types are described in §9.3.

### 4.5 Assets

Shows the project folder as a tree and a grid with previews.

- Create folders, scenes, scripts, tilesets, and animation clips. New scripts start from a template with `OnStart` and `OnUpdate`.
- Import by dropping files from outside, or by copying them into the folder with any program. A dropped file goes into the folder that is shown. It gets a number if its name is taken, and files that no loader knows are left out and named.
- Move and rename, which always takes the `.meta` file along, so references keep working. The first scene of the project and files that name an asset only by its path are updated. The open scene changes with its file. If it has unsaved changes, the move is refused until they are saved. Paths in the code of scripts and in the `#include` lines of shaders are not changed, and those files are listed.
- Names that Windows or Linux does not allow are refused.
- Selecting an asset shows its import settings in the Inspector.
- **Find uses** lists the scenes, assets, scripts, and shaders that refer to an asset. Scripts count if they contain its path, and shaders if they include it.
- Dragging an image, clip, or tileset into the Scene view creates an object that shows it. Assets can also be dropped on properties of the Inspector.

**Deleting** first shows what uses the asset. The file moves to `.mutt-cache/trash`, so deletion can be undone, and is removed for good after 30 days, when the project is opened (DEC-044). The open scene cannot be deleted.

Double-clicking a scene opens it, and tilesets and clips open in their panels. Scripts open in the system's default program for `.lua` files. A preference can set a command instead, such as `code -g {file}:{line}` (DEC-039). Clicking a script error in the Log panel opens that line if a command is set. Images and fonts open in their default programs.

**Preferences** apply to all projects and are kept in the user's data folder: the command for scripts, and the time after which a script is stopped ([husky.md §6.3](husky.md#63-m1-endless-loop-protection)). 0 turns the limit off.

### 4.6 Tiles

Edits tilemaps and tilesets.

| Tool | Key | Effect |
|---|---|---|
| Brush | B | Paints the tile or block of tiles chosen in the palette |
| Eraser | D | Clears cells |
| Rectangle | U | Fills a dragged rectangle |
| Fill | G | Replaces connected cells holding the same tile |
| Pick | I | Takes a tile or block from the map |
| From M3: mirror and turn | X, Y, Z | Changes the chosen block as one picture. Z turns to the left, and only square tiles can be turned |

- The Tiles panel has a page for painting and one for the tileset. Choosing a tool or a tile starts painting. The mouse then paints in the Scene view instead of selecting objects, until the user chooses a transform tool, presses Escape, or leaves the page. The keys of the tools work while the panel can be seen.
- The palette shows the image of the tileset. Dragging over it chooses a block, which repeats its pattern in strokes, rectangles, and fills. The pointer is at the top left of the block, and the Scene view shows what a click would paint.
- The active layer is chosen from a list of the scene's `Tilemap` objects, or by selecting its object. Other layers can be dimmed or hidden while painting. This is never saved.
- **Add tile layer** creates the next child of the same parent, with the same tileset, transform, collision layer, and drawing layer, cells of the same size, and an order above the other layers. If the active layer is at the top level, the new one becomes its child, so that both move together. In a scene without a tilemap, the panel creates a parent with a first layer.
- Fast strokes have no gaps, because cells between two pointer positions are filled in.
- Filling an empty area stops at the map's used area plus the visible area, so it cannot run forever. A rectangle or fill of more than 250,000 cells is refused.
- Each stroke or fill is one undo step. Escape gives up a stroke that is in progress.

**Tileset editing (DEC-045).** Creating a tileset asks for an image and tile size, which can be changed later together with the margin and spacing. Clicking tiles marks them as solid or not solid, and dragging marks several with the same value.

A tile with an unusual shape gets a polygon. It is drawn on a large view of the tile, by adding, dragging, and removing corners, which snap to pixels. The shape is always the smallest convex one around the corners, so their order does not matter, and it is saved as soon as it has three. More than eight corners are refused. Clicking such a tile in the palette only selects it, so that a shape is not lost by accident.

Every change is written to the file at once, after checking that the engine would load it, and the open scene follows.

### 4.7 Animation (DEC-045)

Edits `.anim` clips. Choosing an image and frame size cuts it into a grid. Frames are clicked or dragged onto a timeline, where they can be reordered and given durations, all at once or one at a time. A preview plays the clip at normal speed, with looping on or off.

- A click adds a frame at the end, with the duration of the frame before it.
- Several frames are selected with Shift and Ctrl, and dragged, timed, or deleted together. Without a selection, a duration applies to all frames.
- Looping in the preview is separate from whether the clip loops in the game.
- A clip always keeps at least one frame. Every change is one undo step.

This panel arranges existing images. It does not draw them, in line with SCP-004 and SCP-007.

### 4.8 Log and Stats

**Log** lists the last 5,000 messages with filters for severity, category, and text. The same message several times in a row is shown once, with a count. Clicking a message selects the object or asset it names. Messages put names of objects in quotes, and the first one that exists in the scene is used. A right click copies the message.

**Stats** shows a graph of frame time, and the counters from [Beagle](beagle.md#31-m1-statistics), such as draw calls and object count. Each has its value in the last frame, its average over the last 60 frames, and the highest one that is kept. Clicking one shows it in the graph. The numbers of the game and of the editor are listed separately. Release builds collect no statistics, so there the panel only says so.

## 5. Playing

| Button | Shortcut | Effect |
|---|---|---|
| Play scene | F5 | Runs the open scene, including unsaved changes |
| Play project | Shift+F5 | Runs from the project's `startScene`, using the files on disk |
| Pause | F6 | Suspends the game completely |
| Step | F7 | Runs one frame of one fixed step while paused |
| Stop | Shift+Escape | Ends the game |

**Starting.** The open scene is serialized and loaded into a new `World` in play mode, with its own physics and Lua state. If any script fails to load, the error is logged and the game still starts.

**While playing**

- The Game view shows the game through its own camera, at the size of the panel. It can also be set to a fixed resolution or shape.
- The game receives input only while the Game view has focus. Clicking it gives focus, and Shift+Escape always returns it to the editor.
- What is held when the focus goes counts as released. It counts as pressed again when the focus returns, and when a paused game takes a step. The keys F5, F6, and F7 never reach the game.
- Pointer positions are converted, so the game sees the Game view as its whole window.
- The Scene view shows the running game through the editor's camera. Objects can be selected there, but not moved.
- `user://` points to `.mutt-cache/user`, so testing does not touch a player's real saves.
- `Game.quit()` stops playing.
- From M3, a game can hide the cursor over the Game view, but not fill the screen ([greyhound.md §5.3](greyhound.md#53-m3-window-and-cursor)). From M4, it cannot change vertical sync or the frame rate limit there either.

**Inspecting.** The Hierarchy and Inspector switch to the running game and update live. Values can be changed to try things out, but these changes are not commands and are lost on Stop. Objects and components cannot be created, moved in the tree, or removed. Properties that are not part of a scene, such as the velocity of a body, are shown as well. A coloured border and a label make this mode obvious.

The scene document cannot be edited while playing. Scripts and assets can, and changes to asset settings are still ordinary commands that can be undone. Both reload as described in [husky.md §6.2](husky.md#62-m1-hot-reload) and [labrador.md §4.1](labrador.md#41-m1-import-and-reimport).

**How it runs.** The engine is given a platform that passes everything on to the real one, but reports only the events meant for the game and the size of the Game view. The game is drawn to a texture, so nothing in the runtime knows about the editor.

**Stopping** destroys the running world. The scene document was never involved, so it is unchanged. In development builds, a check compares the serialized scene with its state before playing.

**Pausing.** The editor's pause is the "suspend" described in [greyhound.md §3](greyhound.md#3-pausing). It stops everything, including objects marked `runWhilePaused`, and adds no time when resumed.

## 6. Clipboard

Copying places JSON text on the system clipboard, using the scene's object format with the name `mutt.clipboard`. It can be pasted into another project.

- Every pasted object and component receives a new file ID. References inside the copied group are changed to point to the copies.
- References to objects outside the group are kept when pasting into the same scene, and cleared otherwise.
- Copies are placed directly after the originals, under the same parent. If the originals are gone, as after cutting, copies become the last children of the same parent, or of the scene if that is gone too. Names are not changed.
- If only a child and its parent are selected, the child is copied once, as part of the parent.

## 7. Shortcuts

| Shortcut | Action |
|---|---|
| Ctrl+S | Save scene |
| Ctrl+Z, Ctrl+Y or Ctrl+Shift+Z | Undo, redo |
| Ctrl+C, Ctrl+X, Ctrl+V, Ctrl+D | Copy, cut, paste, duplicate |
| Ctrl+A | Select all |
| Delete | Delete selection |
| Ctrl+N, Ctrl+O | New scene, open scene |
| Ctrl+P | Find an asset by name |
| End | Drop to ground, from M3 |

Single-letter shortcuts work only when no text field is active. Tile tool shortcuts apply while the Tiles panel is in use. Shortcuts cannot be changed in M1.

## 8. Tutorial

`docs/wiki/tutorial/first-game.md` takes a new user from an empty project to a controllable character. The target is 30 minutes, checked by someone who has not used Mutt before. It covers creating a project, importing an image, painting a level, writing a movement script, and playing.

A test does every step of it with the same clicks, using the script and the images from the tutorial itself. It cannot tell whether a person understands the text.

## 9. Later milestones

### 9.1 M2: Prefab editing

**Creating.** Dragging an object from the Hierarchy to the Assets panel saves it as a prefab, and the object becomes an instance of it. References to objects outside the prefab are cleared in the file and kept as overrides on the instance. A warning lists them.

- The file is named after the object. If there is already one with this name, a number follows it.
- The object keeps its place, its rotation, and its file IDs. The position and rotation of the root are not a part of the prefab.

**Using.** Dragging a prefab into the Scene view or Hierarchy creates an instance. Instances have their own colour in the Hierarchy.

**Overriding.** Editing an instance changes only that instance. Overridden properties are marked in the Inspector, and right-clicking one offers:

| Command | Effect |
|---|---|
| Revert | Uses the prefab's value again |
| Apply to prefab | Moves the value into the prefab, which updates every other instance |

The same commands exist for added and removed objects and components, and for the whole instance. **Unlink** turns an instance into ordinary objects.

- They are in the menus of the Hierarchy and of the component, and for the whole instance also at the top of the Inspector, which lists what was removed.
- With several objects selected, a value can be reverted for all of them, but only one object at a time can change the prefab.
- A value that refers to an object outside the instance cannot be applied. It stays an override, and a warning names it.

**Editing the prefab.** Double-clicking a prefab opens it in place of the scene, with a bar to return. The scene stays in memory with its unsaved changes. On return, its instances show the new values.

- Prefab edits use the same commands and the same history. Opening a prefab does not clear the history, and undoing a change made in the other document switches to it first.
- Prefabs edited this way are saved with Ctrl+S. **Apply to prefab** saves the prefab at once, like other asset changes, and undo writes the old file back.
- If the open prefab has unsaved changes, returning asks whether to save or discard them. Discarding also removes its commands from the history. Before another scene opens or the editor closes, the question is about all unsaved files.
- A prefab has exactly one root, so objects that are created or pasted at the top level go below it. From [M3](#96-m3-additions) on, this includes instances of other prefabs, unless that would make a circle.
- A command that would write a prefab is refused while this prefab has unsaved changes.
- Playing always uses the scene, also while a prefab is open.
- Internally, an object inside an instance is identified by the path of file IDs from the instance, as in [scene files](corgi.md#73-m2-prefabs).

### 9.2 M2: Crash recovery

- Every 60 seconds, if something changed, unsaved scenes and prefabs are written to `.mutt-cache/recovery/unsaved.json`. This never touches the real files. The interval can be changed in preferences, and 0 turns the copies off.
- All copies are in one file, so they always belong together. It also names the scene that was open.
- Saving a file removes its recovery copy, and closing the project removes all of them. If there are copies when a project opens, the last session therefore ended abnormally.
- The editor then lists the recovered files with their times, and offers to open or discard them. A recovered file opens as unsaved, so nothing is replaced until the user saves. If the project is closed without an answer, the copies stay.
- Copies that cannot be opened are kept beside the others under another name, and a warning says where.
- Only the editor that holds the lock of the project makes and offers copies. A second one that was opened anyway has none.
- Undo history is not recovered.

If an error or an exception ends Shepherd, it writes a last recovery copy before closing, unless a change is only half done. A failed assertion or a crash leaves the copy of the last interval.

### 9.3 M2: Custom property controls

A control can be registered for a type, or by name for the `control` attribute:

```cpp
void MyEditorModule::registerControls(PropertyControls& controls) {
    controls.add<DamageRange>([](PropertyEdit& edit) { /* Dear ImGui calls */ });
    controls.add("angle", drawAngleDial);
}
```

The control receives the current value and returns a new one. Undo, resetting, overrides, and mixed values work without extra code, because the Inspector still makes the change.

`MyEditorModule` derives from `EditorModule`. A control by type is for registered structs and enums, also inside lists and other structs. If a property has both, the name goes before the type. If the editor has no control with the name, for example because it is the standard editor, it shows the usual one.

Editor code for a game's module goes in a separate target, `my_module_editor`, passed to `mutt_add_game(... EDITOR_MODULES my_module_editor)`. It is never part of the game.

```cmake
if(TARGET mutt::shepherd_ui)         # this copy of the engine has the editor
    add_library(my_module_editor STATIC src/my_module_editor.cpp)
    target_link_libraries(my_module_editor PRIVATE my_module mutt::shepherd mutt::imgui)
endif()
```

```cpp
MUTT_GAME_EDITOR_MODULE(my_module_editor, my_game::MyEditorModule);
```

`samples/cpp_module` has a control for the speed of its component.

### 9.4 M2: UI editing

Selecting an object under a `Canvas` switches the Scene view to that canvas, shown flat without the world. A list offers common window shapes to test the layout. The move and scale handles change `offset` and `size`, and lines show what an element is anchored to. A small grid of buttons sets `horizontal` and `vertical` together.

- The canvas has a view of its own, so the place in the world is kept. "Back to world" clears the selection. Clicking an empty place selects the canvas itself.
- A canvas that is not active is shown as well, so that a hidden menu can be edited. Objects inside it that are not active are left out, as in the game.
- The scale tool drags the sides and corners of the most recently selected element, and the opposite side stays where it is. In a direction that stretches, dragging changes the margins instead.
- Lengths land on whole UI units, or on the grid if snapping is on. The grid for the UI is 10 units and can be changed.
- Setting anchors with the buttons also changes the offset and the margins, so that the element stays where it is in the window shape that is shown. The Inspector changes only the anchor.
- Elements in a `UIStack` can be resized but not moved, because the stack decides about their place.
- Papillon lays out and draws the canvas, with `UiService::preview` and `drawPreview`, so it looks exactly like in the game.

### 9.5 M2: Other additions

| Panel | Added |
|---|---|
| Assets | Sounds are played by opening them or from the menu, and stopped or moved in the Inspector. The Inspector shows fonts with sample text, which can be changed, in three sizes |
| Animation | Events on the selected frames, and the lists for [states](poodle.md#31-m2-states). Transitions are dragged into another order. A new file of states begins with one state, whose clip is chosen |
| Tiles | Tile properties, which are added, changed, and removed below the large view of a tile, and one-way tiles as a fourth kind of collision |
| Stats | Pages for the numbers of M1, [captures](beagle.md#32-m2-profiling), and the [resource report](beagle.md#33-m2-resource-report). Clicking an asset in the report selects it |
| Project settings | Pages for Audio and Export, input contexts, and the [identifier and save version](mutt.md#63-m2-project-identity) of the project. The actions of the `ui` context can only get other inputs |
| Scene view | The bounds of the selected camera, as a rectangle. Its sides and corners are dragged, and a square in the middle moves it. Snapping applies. A camera gets its first bounds in the Inspector |
| Project menu | [Export](bernard.md#2-running-an-export) |

- Removing a state removes its transitions. A parameter can only be removed when nothing uses it. Giving it another kind resets its conditions.
- Every change to animation states is one undo step and is written at once, like those to clips.
- Sounds in the editor use a player of their own, `basset::ClipPlayer`. It opens the audio device when the first sound is played.

### 9.6 M3: Additions

| Place | Added |
|---|---|
| Prefabs | Instances can be placed in a prefab. A value that an outer prefab changes has a weaker mark, and its tooltip names that prefab. "Apply to prefab" offers a list of the levels, from the innermost to the outermost |
| Scene view | Selected emitters play while their object is selected, with buttons to restart and stop. Lights show their radius, which can be dragged, and positional sounds their two distances. A switch turns lighting off |
| Inspector | Controls for ranges, a list of colours, and materials, whose values come from the inputs of their shader |
| Log | Mistakes in shaders, with a double-click that opens the file at the line |
| Assets | "Import Tiled map" and "Import again" ([dachshund.md §5.7](dachshund.md#57-m3-importing-maps-from-tiled)). New materials, shaders, and string tables are made from templates |
| Tiles | Turning and mirroring the brush, with X, Y, and Z. The palette of a combined tileset shows one of its parts at a time |
| Project settings | Sorting and lighting of each layer, and a page for languages |
| Strings | A table of all keys and languages, which marks missing texts. It opens from a `.strings` file, and from the **Project** menu |
| Hierarchy | While playing, one group for each loaded scene |

- "Import Tiled map" is in the **+** menu of the Assets panel. It imports into the folder that is shown, unless another one is chosen. "Import again" is in the menu of a prefab that was made this way. It only opens the dialog if something is wrong, or if files would be lost.
- An emitter that plays in the editor uses its own time. It never changes the scene, and undo does not know about it.
- As in M1, a control for a value of a material changes the file at once and can be undone.
- A value of three or four numbers is shown as a colour if the file has a colour, or if its name contains `color` or `colour`. When a material gets another shader, it keeps the values that both have.
- The Scene view shows materials, but not the effects of cameras. The Game view shows both.
- The Strings window changes the files at once, and each change is one undo step, also if it concerns several files. A new key goes into the file of the first language. Removing a text leaves it out of its file. Renaming a key does not change the scenes and scripts that use it, and the window says so.
- A `.strings` file that belongs to no language of the game is shown alone.

### 9.7 M3: Drop to ground

**Edit > Drop to ground**, or the End key, moves each selected object straight down until it rests on the first solid thing below (DEC-082). It is one undo step for all of them.

- The part that touches the ground is the character controller or the solid colliders of the object and its descendants. If there are none, it is the bottom of its picture.
- Ground is solid tiles, solid colliders, and one-way platforms, on layers that the object's layer collides with. Triggers and everything that is selected do not count. An object without a collider lands on every layer.
- A character ends as far above the ground as it rests in the game.
- What the object is already inside of does not count as ground, so an object that is sunk into the floor falls through it. It must be placed above the floor first.
- An object with nothing below it stays where it is, and a message says so.
- The shapes are calculated from the properties of the components, because no physics runs while editing ([boxer.md §6](boxer.md#6-debug-drawing)).
- An object that touches a wall or the edge of a platform only with its side goes past it. It has to be above the ground by more than 0.01 units of its width.
- An element of a canvas is not in the world, so it stays.

## 10. Tests

Most tests use the `mutt_shepherd` library without a window.

- A fixed sequence of at least 50 mixed edits, covering every kind of patch, is undone and redone. The serialized scene and the changed files match byte for byte at every step.
- After playing for 100 frames and stopping, the serialized scene is identical to before.
- A scene saved by the editor loads in Whippet with the same property values.
- Every property type can be read, changed, reset, and undone through its control's logic.
- The sample game is played for 100 frames with input. The scene is unchanged afterwards.
- The panels are used through their controls, by label, with a simulated pointer and keyboard. One test creates a project, builds a scene, saves it, and runs it.
- Handles move, rotate, and scale one and several objects correctly, including a selected parent and child. Snapped positions are exact multiples of the grid.
- Duplicated groups refer to their own copies.
- Deleting an object that others refer to, then undoing, restores the references.
- Moving an asset keeps references working. Deleting and undoing restores the file and its `.meta`.
- A command whose files another program has changed cannot be undone, and changes nothing. A move that fails halfway is taken back.
- Opening and saving a project with a missing C++ module changes nothing in the file.
- In M2: a prefab is created, edited, applied, and reverted, with undo at every step. Overrides on other instances are kept.
- In M2: killing the editor and opening the project again offers the changes from the last recovery copy. Discarding them changes nothing.
- In M2: a test module adds a control for its own type without changes to the Inspector, and undo works with it.
- In M3: an instance inside a prefab is edited and applied on each level, with undo at every step. A circle is refused.
- In M3: what drops to the ground stops at the highest ground below it, as one undo step for all selected objects.
- In M3: a Tiled map is imported, changed, and imported again through the panels.
- The M1 sample, `samples/platformer_editor`, has the same level as the M0 sample. It is rebuilt from an empty project by a script of commands, and matches the committed version. IDs are random, so only what refers to what is compared.

By hand, for the M1 exit test: a person builds the sample level using only the editor and Lua scripts.

## 11. Requirements owned

| Requirement | Where |
|---|---|
| SER-004 | §4, §10 |
| TEC-010 | §1 |
| EDT-001 | §2.1 |
| EDT-002 | §1, §10 |
| EDT-003 | §4.1 |
| EDT-004 | §4.3 |
| EDT-005 | §4.4 |
| EDT-006 | §4.5 |
| EDT-007 | §4.3 |
| EDT-008 | §4.4 |
| EDT-009 | §4.2 |
| EDT-010 | §5 |
| EDT-011 | §5 |
| EDT-012 | §5 |
| EDT-013 | §5 |
| EDT-014 | §5 |
| EDT-016 | §4.4 |
| EDT-018 | §9.3 |
| EDT-019 | §3.2, §3.3 |
| EDT-020 | §2 |
| EDT-021 | §4.1, §6 |
| EDT-022 | §4.2 |
| EDT-023 | §9.2 |
| EDT-024 | §4.6 |
| EDT-026 | §9.1 |
| EDT-027 | §9.7 |
| NFR-008 | §8 |
