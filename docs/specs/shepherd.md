# Shepherd: Editor

| | |
|---|---|
| Target | `shepherd` (program) |
| First needed | M1 |
| Depends on | all runtime modules, Bernard |
| Third-party | Dear ImGui with docking |

Shepherd is the visual editor. **Status: direction only.** The SRS asks for a separate Editor Workflow Specification, which should settle the details before M1 begins.

## 1. Main ideas

**The same engine.** Shepherd uses the public API of the runtime modules and saves through the same serializer. It has no private scene format.

**Every change is a command.** Panels never change a scene directly. A command stores the affected objects as Collie values, before and after. Undo restores the first and redo the second, which makes both exact down to the byte. Dragging a handle or painting a stroke is one command.

**Playing uses a copy.** Pressing Play serializes the edited scene and loads it into a new `World` with its own physics and Lua state. Stopping discards that world. The edited scene is never touched.

## 2. Panels

| Panel | Purpose |
|---|---|
| Viewport | Pan, zoom, select, and move, rotate, or scale objects, with snapping |
| Hierarchy | Create, rename, reparent, and delete objects |
| Inspector | Edit properties. Built from Collie's metadata, for C++ components and scripts alike |
| Assets | Browse and move files together with their `.meta` files, and edit import settings |
| Tiles | Paint, erase, and fill |
| Log and statistics | Shows data from Beagle |

While playing, the Hierarchy and Inspector show the running world. Changes made there are lost on Stop, and the panels look clearly different to signal this.

## 3. Copy and paste

Copied objects use the scene file format. Pasting gives each object a new file ID, and references inside the copied group point to the copies.

## 4. By milestone

| Milestone | Added |
|---|---|
| M1 | Everything above, project creation and settings, and script reloading |
| M2 | Prefab editing, crash recovery, custom property editors, and export through [Bernard](bernard.md) |
| M3 | Shader import errors, particle editing, and Tiled import |

## 5. To settle before M1

- Whether several scenes can be open in tabs.
- How a project with C++ modules opens. Shepherd must be built with those modules (DEC-036), so the workflow needs to be easy to follow.
- Which text editors open when a script is double-clicked.

## 6. Requirements owned

| Requirement | Where |
|---|---|
| SER-004 | §1, §2 |
| TEC-010 | Introduction |
| EDT-001 | Introduction |
| EDT-002 | §1 |
| EDT-003 | §2 |
| EDT-004 | §2 |
| EDT-005 | §2 |
| EDT-006 | §2 |
| EDT-007 | §2 |
| EDT-008 | §2 |
| EDT-009 | §2 |
| EDT-010 | §1 |
| EDT-011 | [greyhound.md §3](greyhound.md#3-pausing) |
| EDT-012 | §1 |
| EDT-013 | §2 |
| EDT-014 | §1 |
| EDT-016 | §2 |
| EDT-018 | §4 |
| EDT-019 | §1 |
| EDT-020 | §4 |
| EDT-021 | §3 |
| EDT-022 | §2 |
| EDT-023 | §4 |
| EDT-024 | §2 |
| EDT-026 | §4 |
| NFR-008 | §2, checked by the 30-minute tutorial |
