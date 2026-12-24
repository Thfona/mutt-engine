# Proposal: M4, assistants

| | |
|---|---|
| Status | **Proposed.** Nothing in here is part of the SRS or built yet |
| Date | December 24, 2026 |
| Goal | An AI assistant can look at a Mutt project, change it, and try the game out |

An assistant such as Claude can already edit the files of a project. It cannot see what a scene looks like, know which properties a component has, or find out whether its change works. M4 gives it tools for that, through the [Model Context Protocol](https://modelcontextprotocol.io/specification/2026-07-28) (MCP), an open protocol that many AI programs support.

## 1. What you decide

If you agree with everything, one "yes" is enough. Otherwise, name the row.

| | Question | Proposal | Other choice |
|---|---|---|---|
| 1 | Where does it run? | A separate program that the assistant starts. It opens the project by itself | Inside the open editor, where changes appear live. It needs a protected connection between programs, and can follow later with the same tools |
| 2 | When are edits saved? | At once. Each edit is one step that the assistant can undo | Only when the assistant asks to save. An edit could then be forgotten, and you would not see it |
| 3 | What may it change? | Files of the project, and nothing else. Deleted files go to the project's trash folder, which keeps them for 30 days. An option makes it read-only | Exporting games as well, which writes outside of the project |
| 4 | What may a game do that it starts? | The same as in the editor. It has no window and makes no sound, and its saves are kept apart from yours | Showing the game in a window while the assistant plays |
| 5 | What is it called? | Module **Kelpie**, after a sheepdog that works on command but thinks for itself. The program is `mutt_mcp`, so users never see the breed | Any other breed |

## 2. What it is like to use

You add `mutt_mcp` to your AI program once, with the folder of your project. Then you can ask for things like:

- "Why does the player fall through the bridge in the second level?"
- "Add three more bones to the first level, where the player can reach them."
- "Play the level and tell me whether the jump at the end is possible."

For the second one, the assistant would read the scene, look at a picture of it, add the bones, run the game with simulated keys, and look at the result.

**With the editor open.** Scripts and other assets that the assistant changes are reloaded within about a second, as with any other program. If it changes the open scene, the editor asks whether to reload it, as it does today. If you have unsaved changes in that scene, you have to choose one of the two versions, so save before you ask for a change to it.

## 3. Tools

Names are those that the assistant sees.

| Group | Tool | What it does |
|---|---|---|
| Learn | `project_info` | Settings, layers, input actions, the first scene, and problems when opening |
| | `list_assets` | Files of the project with their types, filtered by folder, type, or name |
| | `describe_component` | The properties, methods, and events of a component, or a list of all components |
| | `search_docs`, `read_docs` | The manual and the Lua reference of exactly this version |
| Look | `read_scene` | The tree of objects of a scene or prefab |
| | `read_object` | Everything about one object, in a file or in a running game |
| | `draw_scene` | A picture of a scene, or of a part of it |
| | `read_file` | A script, shader, or other text file |
| Change | `edit_scene` | A list of changes to a scene or prefab: add, remove, or move objects, add or remove components, set properties, place prefabs. All of them happen, or none |
| | `create_prefab` | Makes a prefab of an object |
| | `paint_tiles` | Sets, fills, or clears cells of a tilemap |
| | `write_file` | Writes a text file, and reports errors in a script or shader at once |
| | `manage_asset` | Creates, moves, renames, or deletes an asset, or changes its import settings. References stay intact |
| | `undo`, `redo` | The assistant's own changes only |
| Try | `check_project` | Loads every asset and lists what is wrong |
| | `start_game` | Starts a scene or the project, and returns the name of this run |
| | `play_game` | Runs a number of frames while pressing and releasing the given keys, buttons, or the pointer. Returns what was logged |
| | `game_picture` | What the player would see now |
| | `stop_game` | Ends the run |

That is 21 tools. A list that is too long makes assistants worse at choosing, so new ones should replace others where they can.

Not included: a tool that runs commands of the system, one that runs any Lua code, exporting, and access to the internet.

## 4. Requirements

They would get a new section in the SRS, with the prefix AST and milestone M4.

**AST-001 — Assistant Access** (Must)
The engine shall include a program that gives AI assistants access to one project through the Model Context Protocol, on Windows and Linux.
*Verification:* A test program that speaks the protocol connects, lists the tools, and uses each of them on both platforms.

**AST-002 — Reading a Project** (Must)
An assistant shall be able to read the scenes, prefabs, objects, components, assets, and settings of a project.
*Verification:* For both sample games, what the tools report matches the files.

**AST-003 — Editing a Project** (Must)
An assistant shall be able to edit scenes, prefabs, tilemaps, and assets with the same commands and checks as the editor.
*Verification:* A scene edited with the tools is byte for byte the same as one edited with the editor's commands. A change with a mistake in it changes nothing, and says why.

**AST-004 — Undo** (Must)
Each edit shall be one step that can be undone. If someone else changed the file since, it shall not be overwritten.
*Verification:* Undoing all steps restores every file. An edit or undo after a change by another program is refused and leaves that change intact.

**AST-005 — Trying the Game** (Must)
An assistant shall be able to run the game without a window, supply input, and read objects and the log.
*Verification:* A test finishes the first level of Good Boy using only the tools, and two runs with the same input give the same result.

**AST-006 — Pictures** (Must)
An assistant shall be able to get pictures of a scene and of the running game.
*Verification:* The pictures match the reference images of the same places. Without a usable graphics driver, a message says so, and all other tools still work.

**AST-007 — Limits** (Must)
The tools shall read and write only inside the project folder, apart from the documentation of the engine. No tool shall start another program or use the network. A read-only option shall refuse every change.
*Verification:* Paths that lead outside are refused, also through links. With the read-only option, no asset, scene, or setting of the project changes.

**AST-008 — Reliability** (Must)
A mistake in a request, a script that does not end, or a broken project file shall lead to an error message, and the program shall go on.
*Verification:* Tests send broken messages, unknown tools, wrong values, and a script with an endless loop. The next request works.

**AST-009 — Documentation for Assistants** (Should)
An assistant should be able to search and read the manual and the scripting reference that belong to the installed version.
*Verification:* A search for each component finds its description, without an internet connection.

**AST-010 — Projects with C++ Modules** (Should)
A game with its own C++ modules should get this program with the modules included, as it gets its own editor.
*Verification:* The program of `samples/cpp_module` describes and edits the component of its module.

**Exit test of M4:** A test client builds the level of the M0 sample with nothing but the tools and plays it to the end, on Windows and Linux. After that, you ask an assistant for a change to a sample game, and it makes the change and shows that it works.

## 5. Decisions

| ID | Decision | Resolution |
|---|---|---|
| DEC-084 | Where assistants connect | A separate program for one project. No connection to an open editor in M4 |
| DEC-085 | Protocol | Messages over standard input and output only. MCP versions 2026-07-28 and 2025-11-25, written on top of Collie's JSON. No new library |
| DEC-086 | Saving edits | Each edit is saved at once, as one step. It is refused if the file was changed by someone else since it was read |
| DEC-087 | What assistants may change | The project folder only. Deleting uses the trash of DEC-044 |
| DEC-088 | Games run by assistants | No window and no sound. Time is supplied, so results do not depend on the speed of the machine. Saves go to `.mutt-cache/assistant` |

**Why two versions of the protocol.** The one from July 2026 works without a handshake at the start, which all earlier ones need. AI programs change over at different times, and the specification allows supporting both.

## 6. How it would be built

| | |
|---|---|
| Target | `mutt_kelpie` (library) and `mutt_mcp` (program) |
| Depends on | all runtime modules, Shepherd without its interface |
| Third-party | none |

- **Most of it exists.** Shepherd's logic does not depend on its panels, and its tests edit projects without a window. Dalmatian can draw without one. Whippet can check a project. New are the protocol, the tools, and simulated input for a game outside of tests, which only Terrier has now.
- **The log.** The protocol does not allow anything else on standard output, but Beagle's console log writes there. This program sends its log to standard error.
- **One thread for the engine.** Another one reads messages and hands them over, so that a request can be cancelled while a game runs. Only the main thread touches a world or Lua, as everywhere else.
- **Nothing is remembered silently.** Tools name the scene or the run that they mean, as the protocol recommends.
- **Rule for dependencies.** Kelpie needs a new row in the table of `mutt.md`. No other module may depend on it, and exported games do not contain it.

| Stage | Work | Result |
|---|---|---|
| 1 | Protocol, `mutt_mcp`, the tools that learn and look, documentation | An assistant can answer questions about a project |
| 2 | Editing, undo, limits, read-only option | It can change a project safely |
| 3 | Running games, input, pictures | It can see whether its change works |
| 4 | C++ modules, a page in the manual, the exit test | M4 is complete |

Each stage is useful by itself. Stage 1 begins by connecting a real AI program to a small prototype, on both systems.

## 7. Risks

- **An assistant can make mistakes.** Undo ends when the program does. Projects should be under version control, and the manual would say so.
- **Text in a project can mislead an assistant.** A downloaded project could contain a comment that tells it to do something. The limits above keep these tools inside the project, but not other tools that the assistant may have.
- **Running a game runs its scripts.** They cannot reach files or the network, but they can use up memory, as in the editor today.
- **Two programs use one project.** The editor and `mutt_mcp` would both write imported files to `.mutt-cache`. Whether this is always safe has to be tested in stage 1, before anything can edit.
- **Pictures need a graphics driver.** Computers without one have to use a software driver, as CI does.
- **The protocol changes.** Its latest version removed features that older ones had. Only the parts that tools need would be used, which keeps later updates small.

## 8. If you approve

The requirements and decisions go into the SRS, `kelpie.md` is written, `mutt.md` and the traceability table are updated, and this file is removed. Then stage 1 starts. Problems that you find while testing the games come first.
