# Kelpie: Assistants

| | |
|---|---|
| Target | `mutt_kelpie` (library) and `mutt_mcp` (program) |
| First needed | M4 |
| Depends on | all runtime modules, Shepherd without its interface |
| Third-party | none |

A kelpie is a sheepdog that works on command but thinks for itself. This module lets an AI assistant look at a project, change it, and try the game out, through the [Model Context Protocol](https://modelcontextprotocol.io/specification/2026-07-28) (MCP).

The program is called `mutt_mcp` and not after the breed, because its name is entered in the settings of other programs, where it has to say what it is.

## 1. Usage

```text
mutt_mcp --project <folder> [options]
```

| Option | Effect |
|---|---|
| `--project <folder>` | The project. Required, and the only one that the program ever touches (DEC-087) |
| `--read-only` | Leaves out every tool that changes the project |
| `--gpu <name>` | `d3d12`, `vulkan`, or `none`, which gives up pictures, for a computer whose graphics driver causes trouble |
| `--log-level <level>` | Lowest severity to log |

The AI program starts it, and stops it by closing its input. The exit code is 0 then, and 1 if the arguments are wrong. A project that cannot be opened is not a reason to exit: every tool then answers with the reason, because an AI program may not show why a server ended.

**The log** goes to standard error. Standard output belongs to the protocol, so Beagle's `ConsoleSink`, which writes there, is not used.

## 2. Protocol

Messages are JSON-RPC 2.0, one on each line, over standard input and output (DEC-085). No network is involved.

- **Versions.** `2026-07-28`, in which each request names its version, and `2025-11-25`, which begins with `initialize`. Other versions get an answer that names these two.
- **Methods.** `server/discover`, `tools/list`, `tools/call`, and for the older version `initialize` and `ping`. Of the notifications, `notifications/cancelled` is used, and others are ignored. The only capability is `tools`.
- **Results.** A tool returns text, and a picture as PNG. Data is returned as JSON, in `structuredContent` and as text, as the protocol recommends for older clients.
- **Mistakes.** Unknown methods and unknown tools are errors of the protocol. Everything else that goes wrong, including wrong arguments, is a result with `isError`, so that the assistant reads the reason and can react to it.
- **Schemas.** Each tool describes its arguments with a JSON Schema. The same description checks them, so the two cannot differ. Unknown arguments are refused, because they are usually misspelled.
- **Limits.** A message has at most 16 MB. A longer one is skipped and answered with an error.

**Threads.** One thread reads lines and passes them on. The main thread answers them one after the other, since only it may touch a world or Lua. A cancelled request that has not started is dropped. A running game is stopped between two frames.

**State.** The program remembers the opened project, the history of its own changes, and the game that it runs. Each tool names the scene or the run that it means, so an assistant never has to know what is "open".

## 3. Tools

Paths are virtual, such as `res://scenes/main.scene`. Objects are named by their file ID, or by their path in the tree, such as `Level/Player`. The beginning of the path can be left out if only one object fits, so `Player` is enough in most scenes. Long results are cut off, say so, and say how to get the rest. Warnings and errors that the engine logs while a tool runs are added to its answer.

### 3.1 Learning

| Tool | Arguments | Result |
|---|---|---|
| `project_info` | | Name, first scene, layers, input actions, languages, version of the engine, and problems when opening |
| `list_assets` | `folder`, `type`, `name` | Paths, types, and sizes |
| `describe_component` | `name` | Properties with type, default, and range, then methods and events. Without a name, all components with one line each. Works for services and other types as well |
| `search_docs` | `text` | Parts of the manual and the Lua reference that contain all words, the best first |
| `read_docs` | `page`, `heading` | A page or a part of one |

The documentation is built into the program, so it always belongs to the same version.

### 3.2 Looking

| Tool | Arguments | Result |
|---|---|---|
| `read_scene` | `path` or `game`, `object`, `depth` | The tree with names, IDs, components, and prefabs, or the part below an object. At most 300 objects at once |
| `read_object` | `path` or `game`, `object` | All components with their properties. In a game also those that are not saved, such as a velocity |
| `draw_scene` | `path`, `object`, `center`, `height`, `width_pixels` | A picture, and which part of the world it shows. Without a place, all of the scene or of the object. For an object with a Canvas, that menu alone. Translated texts are missing, because only a running game fills them in |
| `read_file` | `path`, `first_line`, `lines` | A text file with line numbers |

Scenes and prefabs are read from their files each time, so the answers never depend on what was looked at before.

### 3.3 Changing

| Tool | Arguments | Effect |
|---|---|---|
| `edit_scene` | `path`, `name`, `changes` | The changes below, as one step |
| `create_prefab` | `scene`, `object`, `path` | Makes a prefab of an object |
| `paint_tiles` | `scene`, `object`, `areas` | Sets or clears rectangles of cells |
| `write_file` | `path`, `text`, or `old` and `new` | Writes a text file, or replaces one place in it. The answer has the errors of a script or shader |
| `manage_asset` | `action`, `path`, `to`, `settings` | `create_folder`, `create_scene`, `move`, `delete`, or `settings` |
| `undo`, `redo` | | The last step of this program |

A change of `edit_scene` has a `do`: `add_object`, `add_prefab`, `remove_object`, `move_object`, `add_component`, `remove_component`, `set`, or `reset`. The changes after it can name an object that was just added.

Values have the form in which `read_object` shows them, so everything that was read can be set again. Assets are given by path, and objects by ID or by path in the tree. The answer lists the new objects, and problems such as a component that lacks something.

- **Commands.** Everything goes through the [commands](shepherd.md#32-commands) of Shepherd, with the same checks. If one change fails, none is made, and the answer says which one failed and why. One step paints at most 250,000 cells.
- **Saving.** Each step is saved at once (DEC-086). If another program changed the file since it was read, the edit is refused. The assistant then reads it again. A file that it never read can be changed in parts, because nothing is lost by that. `write_file` replaces all of an existing file only after it was read.
- **Mistakes in scripts.** A file with a mistake is still written, and the answer names the mistake, so that the next step can repair it. Only `project.mutt` must be valid, or the project would not open any more.
- **History.** Opening a scene ends the history of a document (DEC-046). Kelpie therefore remembers what each step did to the files, so that undo also works after steps in several scenes. An undo is refused if another program changed one of the files since, or put something into a folder that would go away. Such a step is then forgotten. The history has the [limits](shepherd.md#33-history) of the editor, and ends with the program. Folders that were made for a new file stay when it is undone.

### 3.4 Trying

| Tool | Arguments | Result |
|---|---|---|
| `check_project` | | Everything that `whippet --check` finds |
| `start_game` | `scene`, `width`, `height`, `keep_saves` | The name of the run, and what was logged. The first frame has run |
| `play_game` | `game`, `steps` | What was logged and printed, the time, the scenes, the control in focus, and whether the game ended |
| `game_picture` | `game` | What the player would see |
| `stop_game` | `game` | |

A step of `play_game` presses or releases inputs such as `key:Space`, moves the pointer, types text, and then runs a number of frames. `pad:-LeftStickX` pushes a stick the other way, `pad2:South` is on a second gamepad, and `mouse:WheelUp` turns the wheel by one step. All steps are checked before the first one runs.

- Each frame takes 1/60 of a second, whatever the machine (DEC-088). Two runs with the same steps give the same result, unless the game uses random numbers without a seed. One call runs at most 3,600 frames, and ends early after a minute of real time. The game can then go on.
- The game has no window and makes no sound. It cannot fill the screen or change the clipboard.
- `user://` points to `.mutt-cache/assistant`. It is emptied when a game starts, unless `keep_saves` is given, or an old save would change the result.
- The game has an engine of its own, without worker threads, so that it cannot disturb the tools that edit. Files and scripts that have changed are loaded again before each `play_game`, as in the editor. Changes of a scene or of `project.mutt` need a new start.
- Every frame is drawn, because what the player saw last decides where the pointer is. The picture is that of the last frame.
- One game runs at a time. Starting another one ends the first.
- A script that does not end is stopped, as in [husky.md §6.3](husky.md#63-m1-endless-loop-protection).

## 4. Limits

- Every path goes through Labrador, which refuses `..`. Kelpie also refuses a path that leaves the project through a link in the file system, and hidden files and folders such as `.git`, which can contain passwords.
- `write_file` only writes `project.mutt` and files that end with `.lua`, `.hlsl`, `.hlsli`, `.material`, `.tileset`, `.anim`, `.states`, `.strings`, `.txt`, `.md`, `.json`, or `.csv`. None of them is a program that a system would start. `CMakeLists.txt`, `CMakePresets.json`, `CMakeUserPresets.json`, and `package.json` are refused, also as the new name of a file, because other programs take commands from them. Scenes and prefabs are changed with `edit_scene`, and `.meta` files with `manage_asset`.
- Assets behind a link that leads out of the project can be used by the game, but not be read or changed as files. Their missing `.meta` files are not created.
- Deleting moves something to the project's trash (DEC-044).
- No tool starts a program, uses the network, or runs Lua code that is not in the project.
- `--read-only` leaves the changing tools out of the list, and refuses them as well. Games can still run. They only write to `.mutt-cache`. Not even missing `.meta` files are created, which every other program does when it opens a project ([labrador.md §2.1](labrador.md#21-asset-index)).

These limits hold for this program only. An assistant may have other tools with other limits.

## 5. Sharing a project with the editor

The editor and `mutt_mcp` can have the same project open. If the assistant changes the open scene, the editor asks whether to reload it ([shepherd.md §3.1](shepherd.md#31-scene-document)). Kelpie does not take the lock of the editor, or the editor would warn each time.

Both write to `.mutt-cache`, and create missing `.meta` files. A test lets two programs do this at the same time. It found two problems on Windows, which are solved in [newfoundland.md §3](newfoundland.md#3-files) and [labrador.md §2.1](labrador.md#21-asset-index).

Before each tool, Kelpie looks for files that other programs have changed. If the project file has changed, it opens the project again.

## 6. Games with C++ modules

`mutt_add_game` also creates `my_game_mcp`, which contains the modules of the game, in the same way as [its editor](shepherd.md#23-projects-with-c-modules).

## 7. Tests

- A client in the tests speaks both versions of the protocol with the real program, on both platforms, and uses every tool.
- Broken messages, unknown methods, wrong arguments, and an endless script get an error, and the next request works.
- What the tools report for both sample games matches the files.
- A scene edited with the tools is byte for byte the one that the editor's commands make. Undoing all steps restores every file.
- A file that another program changed is not overwritten.
- Paths that lead outside are refused, also through links. `--read-only` changes no asset, scene, or setting.
- The first level of Good Boy is finished with the tools alone, twice with the same result.
- Pictures match the reference images of the same places. Without a GPU, a message says so, and other tools work.
- Two programs that import the same project at once both succeed.
- **Exit test:** the level of the M0 sample is built with the tools alone and played to the end.
- **Exit test, by hand:** an assistant changes a sample game and shows that it works. On December 25, 2026, Claude in the desktop app on Windows raised the jump of Good Boy. It measured the jump before and after, kept the bounce from spikes as it was, and played the first level to the end.

## 8. Requirements owned

| Requirement | Where |
|---|---|
| AST-001 | §1, §2 |
| AST-002 | §3.1, §3.2 |
| AST-003 | §3.3 |
| AST-004 | §3.3 |
| AST-005 | §3.4 |
| AST-006 | §3.2, §3.4 |
| AST-007 | §4 |
| AST-008 | §2, §3.4 |
| AST-009 | §3.1 |
| AST-010 | §6 |
