# 2D Game Engine
# Software Requirements Specification (SRS)

| Document information | Value |
|---|---|
| Document | Software Requirements Specification |
| Project | 2D Game Engine |
| Version | 1.19 |
| Status | Approved for M0 to M4 |
| Last updated | December 25, 2026 |
| Target platforms | Windows, Linux |

---

# 1. Introduction

## 1.1 Purpose

This document defines the functional and non-functional requirements for a general-purpose 2D game engine developed from scratch.

The engine will provide a visual editor-driven development workflow, composition-based object architecture, and Lua scripting capabilities.

This document serves as the requirements baseline for subsequent architecture design, implementation planning, and testing.

## 1.2 Project Objectives

The engine shall:

- Provide the tools necessary to develop a variety of 2D games.
- Support a visual development workflow comparable to Godot.
- Use a composition-based object-oriented architecture.
- Provide Lua as its gameplay scripting language.
- Support native desktop game distribution.
- Provide extensible and modular engine subsystems.
- Prioritize maintainability, usability, and extensibility.

## 1.3 Target Game Genres

The engine should support:

- Platformers.
- RPGs.
- Action games.
- Strategy games.
- Metroidvanias.

The architecture should not be restricted to these genres.

## 1.4 Requirement Status Definitions

| Status | Meaning |
|---|---|
| Confirmed | Explicitly selected or agreed upon |
| Proposed | Recommended, but not explicitly approved |
| Open | Requires an architectural or scope decision |
| Deferred | Intentionally postponed to a later development phase |
| Retired | Withdrawn or merged into another requirement; the ID is not reused |

## 1.5 Requirement Priority Definitions

| Priority | Meaning |
|---|---|
| Must | Essential for the intended engine |
| Should | Important, but implementation may be staged |
| Could | Desirable enhancement |
| TBD | Priority has not yet been established |

## 1.6 Milestone Definitions

Each requirement is assigned to the milestone in which it must first be verified. Priorities apply within the milestone: a milestone is complete when its exit test and all of its Must requirements pass.

| Milestone | Name | Exit test | Must | Should | Could |
|---|---|---|---|---|---|
| M0 | Runtime | A Lua-scripted platformer level runs from a hand-written scene file on Windows and Linux. | 121 | 7 | 0 |
| M1 | Editor core | The same level is built entirely in the editor, with undo, play mode, and saving. | 25 | 14 | 0 |
| M2 | Shippable | A small complete game with UI, audio, saves, and prefabs is exported and runs on clean Windows and Linux machines. | 33 | 29 | 0 |
| M3 | Breadth | An RPG or strategy sample adds Tiled import, pathfinding, and lighting. | 1 | 16 | 0 |
| M4 | Assistants | The M0 level is built and finished using only the tools for AI assistants. An assistant then changes a sample game and shows that it works. | 8 | 7 | 0 |

## 1.7 Platform Coverage by Milestone

| Milestone | Windows | Linux |
|---|---|---|
| M0 onward | Verified | Verified |

In this document, "current platforms" means the platforms marked Verified for the milestone being checked.

## 1.8 Requirement Wording

"Shall" marks a Must requirement, "should" a Should requirement, and "could" a Could requirement. Every active requirement has a verification statement describing how it is checked.

---

# 2. General System Requirements (SER)

## 2.1 Platform Support

**SER-001 — Desktop Platform Support**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The engine shall support development and execution of games on Windows and Linux.

*Verification:* The M0 sample game starts and is completable on Windows and Linux.

**SER-002 — Native Executables**

- Priority: Must
- Status: Confirmed
- Milestone: M2

The engine shall support building native executable applications for its target desktop platforms.

*Verification:* An exported game runs on a clean machine for each platform with no engine or development tools installed.

**SER-003 — General-Purpose 2D Engine**

- Priority: Must
- Status: Confirmed
- Milestone: M3

The engine shall provide general-purpose functionality for developing 2D games without being restricted to a particular game genre.

*Verification:* Sample games from two different genres ship with no genre-specific code in the engine.

**SER-004 — Visual Development Workflow**

- Priority: Must
- Status: Confirmed
- Milestone: M1

The engine shall provide a visual editor as the primary game development environment, with scripting available for implementing gameplay behavior.

*Verification:* The M1 sample level is built from an empty project using only the editor and Lua scripts.

**SER-005 — External Asset Support**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The engine shall support using externally created assets, including images, audio, fonts, and scripts.

*Verification:* The sample game loads a PNG, a font, and a Lua script from its project folder.

**SER-006 — Runtime and Editor Separation**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The engine architecture shall separate editor functionality from runtime functionality while allowing both to use the same underlying engine APIs.

*Verification:* The runtime builds and runs with the editor module excluded.

**SER-007 — macOS Verification**

- Status: Retired

Withdrawn. macOS is no longer a target platform (DEC-069).

---

# 3. Technology Requirements (TEC)

**TEC-001 — Programming Language**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The engine shall be implemented primarily in C++.

*Verification:* Review: engine modules are C++, apart from shaders, scripts, and third-party code.

**TEC-002 — Platform Abstraction**

- Priority: Must
- Status: Confirmed
- Milestone: M0

SDL3 shall be used for platform abstraction and related functionality, including window management, input, and audio integration.

*Verification:* Review: window, input, and audio device access goes through SDL3 only.

**TEC-003 — Physics Library**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The engine shall use Box2D 3.x as its underlying 2D physics simulation library, pinned to an exact version under TEC-008. The pinned version is 3.2.0 (DEC-017).

*Verification:* Physics tests pass against the pinned Box2D version.

**TEC-004 — Scripting Language**

- Priority: Must
- Status: Confirmed
- Milestone: M0

Lua shall be integrated as the engine's gameplay scripting language.

*Verification:* A Lua script moves a GameObject in the sample game.

**TEC-005 — Build System**

- Priority: Must
- Status: Confirmed
- Milestone: M0

CMake shall be used as the project build system.

*Verification:* A clean checkout configures and builds with documented CMake commands on all current platforms.

**TEC-006 — C++ Standard**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The engine shall be written in C++20.

*Verification:* CI compiles with C++20 enabled and compiler extensions disabled.

**TEC-007 — Third-Party Dependency Isolation**

- Status: Retired

Merged into ARC-004.

**TEC-008 — Dependency Version Pinning**

- Priority: Must
- Status: Confirmed
- Milestone: M0

Every third-party dependency shall be pinned to an exact version in the build configuration.

*Verification:* Two clean builds of the same commit resolve identical dependency versions.

**TEC-009 — Audio Library**

- Priority: Must
- Status: Confirmed
- Milestone: M2

The engine shall use the SDL3 version of SDL_mixer for audio decoding and mixing, pinned to an exact version under TEC-008.

*Verification:* The audio tests pass on all current platforms against the pinned SDL_mixer version.

**TEC-010 — Editor UI Framework**

- Priority: Must
- Status: Confirmed
- Milestone: M1

The editor interface shall be built with Dear ImGui using its docking support. The in-game UI system shall remain separate from it.

*Verification:* Editor panels dock, and no game build links Dear ImGui unless debug tools are enabled.

---

# 4. Architecture Requirements (ARC)

## 4.1 General Architecture

**ARC-001 — Modular Architecture**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The engine shall be organized into modular subsystems with clearly defined responsibilities and interfaces.

*Verification:* Each subsystem is a separate build target with a documented public interface.

**ARC-002 — Composition-Based Architecture**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The engine shall use composition-based object-oriented design rather than an Entity Component System architecture.

*Verification:* A new behavior is added to a GameObject by adding a component, without subclassing GameObject.

**ARC-003 — Separation of Responsibilities**

- Priority: Must
- Status: Confirmed
- Milestone: M0

Engine subsystems shall have clearly defined responsibilities and shall minimize unnecessary coupling.

*Verification:* The build graph has no cyclic dependencies between subsystems.

**ARC-004 — Engine-Owned Abstractions**

- Priority: Must
- Status: Confirmed
- Milestone: M0

External library implementation details shall be hidden behind engine-owned interfaces. Game developers shall not be required to use SDL3, SDL_mixer, SDL_ttf, Box2D, or Dear ImGui types when using public engine APIs.

*Verification:* An automated check finds no third-party headers included by public engine headers.

**ARC-005 — Predictable Execution**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The engine shall execute lifecycle callbacks and core systems in the documented order defined by OBJ-019 and RUN-004.

*Verification:* An automated test records callback order over several frames and matches the documented order.

## 4.2 Multithreading

**ARC-006 — Selective Multithreading**

- Priority: Should
- Status: Confirmed
- Milestone: M2

The engine should support selective multithreading for operations that can safely execute independently.

*Verification:* Loading an asset set on worker threads gives the same result as loading it on the main thread.

**ARC-007 — Main Thread Ownership**

- Priority: Must
- Status: Confirmed
- Milestone: M0

GameObject and component lifecycle operations, scene management, Lua execution, gameplay logic, physics coordination, and render submission shall initially be coordinated on the main thread.

*Verification:* Debug builds assert when a main-thread-only API is called from another thread.

**ARC-008 — Background Tasks**

- Priority: Should
- Status: Confirmed
- Milestone: M2

The engine should support background execution for file operations, asset processing, asynchronous loading, and other independent tasks.

*Verification:* A large texture loads in the background without a frame exceeding 33 ms on the reference machine.

**ARC-009 — Safe Structural Changes**

- Priority: Must
- Status: Confirmed
- Milestone: M0

Concurrent operations shall not be permitted to modify GameObject or component ownership structures without appropriate synchronization.

*Verification:* Thread sanitizer reports no data races in the test suite.

---

# 5. GameObject and Component Requirements (OBJ)

## 5.1 GameObjects

**OBJ-001 — GameObject Abstraction**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The engine shall provide a GameObject abstraction representing an individual object within a scene.

*Verification:* GameObjects can be created, found, and destroyed through the public API.

**OBJ-002 — GameObject Identity**

- Priority: Must
- Status: Confirmed
- Milestone: M0

Every GameObject shall have a unique engine-managed identifier.

*Verification:* Identifiers stay unique across 100,000 create and destroy cycles.

**OBJ-003 — GameObject Name**

- Priority: Must
- Status: Confirmed
- Milestone: M0

Every GameObject shall have an editable name.

*Verification:* A changed name persists after saving and reloading the scene.

**OBJ-004 — GameObject Active State**

- Priority: Must
- Status: Confirmed
- Milestone: M0

GameObjects shall support active and inactive states.

*Verification:* An inactive GameObject and its children receive no updates and are not rendered.

**OBJ-005 — Component Collection**

- Priority: Must
- Status: Confirmed
- Milestone: M0

A GameObject shall support owning multiple components.

*Verification:* A GameObject holds several components of different types, and all of them update.

**OBJ-006 — Component Retrieval**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The engine shall provide APIs for retrieving components by type from a GameObject.

*Verification:* Lookup returns the correct component, or an empty result when it is absent.

**OBJ-007 — Component Existence Checks**

- Priority: Should
- Status: Confirmed
- Milestone: M0

The engine should provide APIs for checking whether a GameObject contains a particular component.

*Verification:* The check returns the correct answer before and after adding and removing a component.

## 5.2 Components

**OBJ-008 — Component Abstraction**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The engine shall provide a reusable Component abstraction that encapsulates individual pieces of GameObject functionality.

*Verification:* A custom component can be added without modifying engine source.

**OBJ-009 — Component Lifecycle**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The engine shall control the initialization, activation, updating, and destruction of components, and shall invoke their lifecycle callbacks. Game code shall not invoke lifecycle callbacks directly.

*Verification:* Each callback fires the documented number of times across create, enable, disable, and destroy.

**OBJ-010 — Component Reusability**

- Priority: Must
- Status: Confirmed
- Milestone: M0

Components shall be reusable across different GameObjects.

*Verification:* The same component type works on two unrelated GameObjects with independent state.

**OBJ-011 — Component Properties**

- Priority: Must
- Status: Confirmed
- Milestone: M0

Components shall expose configurable properties that can be inspected, modified, and serialized.

*Verification:* A registered property survives a save and load round trip.

**OBJ-012 — Component Dependencies**

- Priority: Should
- Status: Confirmed
- Milestone: M1

The engine should let a component declare the components it requires. Adding a component should add its missing requirements, and removing a component that others require should be refused with an explanation.

*Verification:* Adding a component with a missing requirement adds it, and removing a required component is refused.

## 5.3 Component Communication

**OBJ-013 — Direct Component References**

- Priority: Must
- Status: Confirmed
- Milestone: M0

Components shall be able to retrieve and communicate directly with other components belonging to the same GameObject.

*Verification:* One component calls another on the same GameObject from C++ and from Lua.

**OBJ-014 — Cross-GameObject References**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The engine shall provide stable engine-managed handles for referencing components and GameObjects belonging to different objects.

*Verification:* A handle to a destroyed object reports invalid and never resolves to a newer object.

**OBJ-015 — Typed Event System**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The engine shall provide a typed event system for communication between decoupled components and engine subsystems.

*Verification:* A subscriber receives only the event types it subscribed to.

**OBJ-016 — Event Subscription Lifecycle**

- Priority: Must
- Status: Confirmed
- Milestone: M0

Event subscriptions shall be safely managed when subscribing components or GameObjects are destroyed.

*Verification:* Destroying a subscriber during dispatch causes no crash and no further deliveries to it.

**OBJ-017 — Event Execution Semantics**

- Priority: Must
- Status: Confirmed
- Milestone: M0

Events emitted during event dispatch shall be queued and delivered in emission order. Dispatch shall enforce a configurable depth limit and log an error when it is exceeded.

*Verification:* Nested emissions arrive in emission order, and a deliberately recursive event stops at the limit and logs an error.

## 5.4 Component Lifecycle

**OBJ-018 — Engine-Managed Lifecycle**

- Status: Retired

Merged into OBJ-009.

**OBJ-019 — Lifecycle Callback Definitions**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The engine shall define a documented lifecycle callback contract. The contract is:

| Callback | Called |
|---|---|
| OnCreate | Once, when the component is constructed and its properties are loaded |
| OnEnable | Each time the component becomes active, including the first time |
| OnStart | Once, before the first update after the component is first enabled |
| OnFixedUpdate | Every fixed step while active |
| OnUpdate | Every frame while active |
| OnDisable | Each time the component becomes inactive, and before destruction if active |
| OnDestroy | Once, when the component is destroyed |

Within a callback phase, components shall run in declared execution order, then in creation order.

*Verification:* Automated tests cover the order and call count of every callback in the table.

---

# 6. Scene Management Requirements (SCN)

## 6.1 Scene Organization

**SCN-001 — Scene Abstraction**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The engine shall provide a Scene abstraction containing GameObjects.

*Verification:* A scene can be created, populated, and destroyed without leaks.

**SCN-002 — Hierarchical Scene Tree**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The engine shall support hierarchical organization of GameObjects through parent-child relationships.

*Verification:* Destroying a parent destroys its children.

**SCN-003 — Multiple Children**

- Priority: Must
- Status: Confirmed
- Milestone: M0

A GameObject shall be allowed to have multiple child GameObjects.

*Verification:* A parent with 1,000 children saves and loads correctly.

**SCN-004 — Single Parent**

- Priority: Must
- Status: Confirmed
- Milestone: M0

A GameObject shall have zero or one parent within its hierarchy.

*Verification:* Assigning a new parent removes the object from its previous parent.

**SCN-005 — Hierarchy Cycle Prevention**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The engine shall prevent cyclic parent-child relationships.

*Verification:* Parenting an object to its own descendant is refused with an error.

**SCN-006 — Transform Hierarchy**

- Priority: Must
- Status: Confirmed
- Milestone: M0

A GameObject's world transform shall be calculated from its local transform and the transforms of its ancestors.

*Verification:* World transforms match expected values for a three-level hierarchy with rotation and scale.

**SCN-007 — Reparenting**

- Priority: Should
- Status: Confirmed
- Milestone: M1

The engine should allow GameObjects to be reparented at runtime and in the editor.

*Verification:* An object is reparented by dragging in the hierarchy panel and through the API.

**SCN-008 — Reparenting Transform Behavior**

- Priority: Should
- Status: Confirmed
- Milestone: M1

Reparenting should preserve the world-space transform by default, with an option to preserve the local-space transform instead.

*Verification:* With the default option, world position, rotation, and scale are unchanged after reparenting under a uniformly scaled parent.

## 6.2 Scene Lifecycle

**SCN-009 — Scene Creation and Destruction**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The engine shall support creating and destroying scenes.

*Verification:* Repeatedly creating and destroying scenes does not increase memory use.

**SCN-010 — Scene Loading and Unloading**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The engine shall support loading and unloading scenes.

*Verification:* Unloading a scene releases resources that nothing else uses.

**SCN-011 — Scene Transitions**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The engine shall provide mechanisms for transitioning between scenes.

*Verification:* The sample game moves between two scenes from a Lua call.

**SCN-012 — Persistent GameObjects**

- Priority: Should
- Status: Confirmed
- Milestone: M2

The engine should support GameObjects that persist across scene transitions.

*Verification:* An object marked persistent keeps its state across a scene change.

**SCN-013 — Asynchronous Scene Loading**

- Priority: Should
- Status: Confirmed
- Milestone: M2

The engine should support asynchronous scene loading.

*Verification:* A loading animation keeps running while the next scene loads.

**SCN-019 — Multiple Loaded Scenes**

- Priority: Should
- Status: Confirmed
- Milestone: M3

The engine should support having more than one scene loaded at the same time.

*Verification:* Two scenes run together, and unloading one leaves the other unaffected.

## 6.3 Prefabs

**SCN-014 — Prefab Assets**

- Priority: Must
- Status: Confirmed
- Milestone: M2

The engine shall support reusable GameObject configurations as prefab assets.

*Verification:* A prefab asset reproduces a multi-object hierarchy.

**SCN-015 — Prefab Instantiation**

- Priority: Must
- Status: Confirmed
- Milestone: M2

The engine shall allow prefabs to be instantiated at runtime and in the editor.

*Verification:* A Lua script instantiates a prefab at a given position.

**SCN-016 — Nested Prefabs**

- Priority: Should
- Status: Confirmed
- Milestone: M3

The engine should support prefabs containing instances of other prefabs. The prefab file format should accommodate nesting from its first version, even though the feature arrives later.

*Verification:* A change to an inner prefab appears in instances of the outer prefab.

**SCN-017 — Prefab Overrides**

- Priority: Should
- Status: Confirmed
- Milestone: M2

The engine should support overriding individual properties on a prefab instance without modifying the prefab asset. Only the overridden properties should be stored with the instance.

*Verification:* An overridden property persists after reload while the prefab asset is unchanged.

**SCN-018 — Prefab Updates**

- Priority: Should
- Status: Confirmed
- Milestone: M2

When a prefab asset changes, existing instances should receive the new value for every property they have not overridden, and should keep their overridden values.

*Verification:* Editing a prefab updates non-overridden values and leaves overridden values alone.

---

# 7. Visual Editor Requirements (EDT)

## 7.1 General Editor

**EDT-001 — Dedicated Visual Editor**

- Priority: Must
- Status: Confirmed
- Milestone: M1

The project shall provide a dedicated visual editor for creating, configuring, and managing games.

*Verification:* The editor launches and opens a project on all current platforms.

**EDT-002 — Shared Engine APIs**

- Priority: Must
- Status: Confirmed
- Milestone: M1

The editor shall use the same underlying engine APIs and data models as the runtime.

*Verification:* A scene saved by the editor loads in the standalone runtime with identical property values.

**EDT-003 — Scene Viewport**

- Priority: Must
- Status: Confirmed
- Milestone: M1

The editor shall provide a visual viewport for viewing and manipulating scenes.

*Verification:* The viewport can be panned and zoomed, and objects can be selected by clicking.

**EDT-004 — Scene Hierarchy Panel**

- Priority: Must
- Status: Confirmed
- Milestone: M1

The editor shall provide a panel displaying the GameObject hierarchy of the current scene.

*Verification:* The panel reflects creation, renaming, reparenting, and deletion immediately.

**EDT-005 — Inspector Panel**

- Priority: Must
- Status: Confirmed
- Milestone: M1

The editor shall provide an Inspector for viewing and editing selected GameObjects and their components.

*Verification:* Changing a value in the Inspector updates the viewport.

**EDT-006 — Asset Browser**

- Priority: Must
- Status: Confirmed
- Milestone: M1

The editor shall provide an interface for browsing and organizing project assets.

*Verification:* Moving an asset in the browser does not break scenes that reference it.

**EDT-007 — GameObject Editing**

- Priority: Must
- Status: Confirmed
- Milestone: M1

The editor shall allow users to create, rename, configure, and delete GameObjects.

*Verification:* Each operation works and can be undone.

**EDT-008 — Component Editing**

- Priority: Must
- Status: Confirmed
- Milestone: M1

The editor shall allow users to add, remove, and configure components.

*Verification:* Each operation works and can be undone, for C++ components and Lua scripts.

**EDT-009 — Transform Manipulation**

- Priority: Must
- Status: Confirmed
- Milestone: M1

The editor shall provide visual tools for manipulating GameObject transforms.

*Verification:* Move, rotate, and scale handles work on single and multiple selections.

## 7.2 Editor Execution

**EDT-010 — Play Mode**

- Priority: Must
- Status: Confirmed
- Milestone: M1

The editor shall allow users to execute the current game or scene directly from the editor.

*Verification:* The current scene runs inside the editor without a separate export.

**EDT-011 — Pause and Resume**

- Priority: Must
- Status: Confirmed
- Milestone: M1

The editor shall allow runtime execution to be paused and resumed.

*Verification:* Pausing stops fixed and variable updates, and resuming continues without a time jump.

**EDT-012 — Stop Execution**

- Priority: Must
- Status: Confirmed
- Milestone: M1

The editor shall allow runtime execution to be stopped.

*Verification:* Stopping releases all runtime objects and returns to the edited scene.

**EDT-013 — Runtime Inspection**

- Priority: Should
- Status: Confirmed
- Milestone: M1

The editor should provide inspection of GameObjects and components during runtime.

*Verification:* Property values update live in the Inspector while the game runs.

**EDT-014 — Runtime State Isolation**

- Priority: Must
- Status: Confirmed
- Milestone: M1

Play mode shall run on a copy of the edited scene. The copy shall be discarded when execution stops, leaving the edited scene unchanged.

*Verification:* After playing and stopping, the serialized scene is identical to its state before play.

## 7.3 Reflection and Property Editing

**EDT-015 — Component Property Discovery**

- Priority: Must
- Status: Confirmed
- Milestone: M0

Component properties shall be declared through explicit C++ registration. A single registration shall supply the metadata used by the Inspector, the serializer, and the Lua bindings.

*Verification:* Registering one property makes it available to serialization and Lua, and to the Inspector from M1.

**EDT-016 — Property Editing**

- Priority: Must
- Status: Confirmed
- Milestone: M1

The editor shall allow supported component properties to be modified through appropriate Inspector controls.

*Verification:* Every built-in property type has a working Inspector control.

**EDT-017 — Property Validation**

- Priority: Must
- Status: Confirmed
- Milestone: M1

The engine shall support validation of editable component properties.

*Verification:* An out-of-range value is rejected or clamped, both in the Inspector and on load.

**EDT-018 — Custom Property Editors**

- Priority: Should
- Status: Confirmed
- Milestone: M2

The editor should support custom Inspector controls for specialized property types.

*Verification:* A custom control is registered for a new type without modifying the Inspector.

## 7.4 Editor Workflow

**EDT-019 — Undo and Redo**

- Priority: Must
- Status: Confirmed
- Milestone: M1

Every editor operation that changes a scene, prefab, or project asset setting shall be undoable and redoable.

*Verification:* A scripted sequence of 50 mixed edits is fully undone and redone, and the scene matches byte for byte each time.

**EDT-020 — Project Management**

- Priority: Must
- Status: Confirmed
- Milestone: M1

The editor shall support creating projects, opening projects, and editing project settings.

*Verification:* A new project opens, runs, and keeps its settings after restarting the editor.

**EDT-021 — Selection and Duplication**

- Priority: Must
- Status: Confirmed
- Milestone: M1

The editor shall support multi-selection, copy, paste, and duplication of GameObjects, including their children.

*Verification:* A duplicated hierarchy keeps its internal references pointing to the copies.

**EDT-022 — Snapping**

- Priority: Should
- Status: Confirmed
- Milestone: M1

The transform tools should support snapping to a configurable grid and rotation increment.

*Verification:* Objects moved with snapping enabled land exactly on grid positions.

**EDT-023 — Crash Recovery**

- Priority: Should
- Status: Confirmed
- Milestone: M2

The editor should save recovery data periodically and offer to restore it after an abnormal exit.

*Verification:* After the editor process is killed, reopening the project offers changes from the last recovery point.

**EDT-024 — Tilemap Painting**

- Priority: Must
- Status: Confirmed
- Milestone: M1

The editor shall provide tools for painting, erasing, and filling tiles on a tilemap layer.

*Verification:* The M1 sample level's tilemap is created in the editor, with undo working for each stroke.

**EDT-025 — Game Export**

- Priority: Must
- Status: Confirmed
- Milestone: M2

The editor shall export a runnable game for the platform it is running on. Exporting for other platforms from the same machine is not required in the initial scope.

*Verification:* A game exported from the editor runs on a clean machine of the same platform.

**EDT-026 — Prefab Editing**

- Priority: Must
- Status: Confirmed
- Milestone: M2

The editor shall support creating a prefab from existing GameObjects and editing prefab assets.

*Verification:* A prefab is created from scene objects, edited, and saved, with undo.

**EDT-027 — Drop to Ground**

- Priority: Should
- Status: Confirmed
- Milestone: M3

The editor should support moving the selected GameObjects straight down until each rests on the first solid surface below it.

*Verification:* A dropped character stands where it would stand in the running game, and one undo step restores every moved object.

---

# 8. Scripting Requirements (SCR)

**SCR-001 — Lua Runtime**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The engine shall integrate Lua as its gameplay scripting runtime.

*Verification:* The runtime executes a Lua script on all current platforms.

**SCR-002 — Script Components**

- Priority: Must
- Status: Confirmed
- Milestone: M0

Lua scripts shall be attachable to GameObjects as components.

*Verification:* Two GameObjects using the same script keep separate state.

**SCR-003 — Script Lifecycle**

- Priority: Must
- Status: Confirmed
- Milestone: M0

Scripts shall receive engine-managed lifecycle callbacks.

*Verification:* A Lua script receives every callback in OBJ-019 in the documented order.

**SCR-004 — GameObject Access**

- Priority: Must
- Status: Confirmed
- Milestone: M0

Scripts shall be able to access their owning GameObject.

*Verification:* A script reads and changes its owner's transform.

**SCR-005 — Component Access**

- Priority: Must
- Status: Confirmed
- Milestone: M0

Scripts shall be able to retrieve and interact with supported components through engine APIs.

*Verification:* A script retrieves a component and changes one of its properties.

**SCR-006 — Cross-Object Access**

- Priority: Must
- Status: Confirmed
- Milestone: M0

Scripts shall be able to reference other GameObjects through engine-managed handles.

*Verification:* Using a handle to a destroyed object gives a Lua-level error or invalid result, not a crash.

**SCR-007 — Engine API Bindings**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The engine shall expose controlled bindings for supported engine functionality.

*Verification:* Every bound function has a test and an entry in the scripting reference.

**SCR-008 — Script Properties**

- Priority: Must
- Status: Confirmed
- Milestone: M1

Scripts shall be able to expose configurable properties to the editor Inspector.

*Verification:* A declared script property appears in the Inspector, and its value is saved with the scene.

**SCR-009 — Script Error Reporting**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The engine shall report script errors through the logging and debugging systems, including the script file, line number, and stack trace.

*Verification:* A deliberate script error is logged with the correct file, line, and stack trace.

**SCR-010 — Script Hot Reloading**

- Priority: Should
- Status: Confirmed
- Milestone: M1

The engine should support reloading scripts without restarting the editor.

*Verification:* Saving a changed script takes effect without restarting the editor.

**SCR-011 — Threading Model**

- Priority: Must
- Status: Confirmed
- Milestone: M0

Lua execution shall initially be coordinated on the main thread.

*Verification:* Debug builds assert if Lua is entered from another thread.

**SCR-012 — Script Sandboxing**

- Priority: Must
- Status: Confirmed
- Milestone: M0

Scripts shall run without access to operating system commands, native module loading, or files outside engine-provided APIs.

*Verification:* Tests confirm that restricted Lua libraries and functions are unavailable to scripts.

**SCR-013 — Lua Version**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The engine shall embed the standard Lua 5.4 implementation, pinned to an exact 5.4 release under TEC-008. The scripting reference shall state the version.

*Verification:* The version reported by the embedded runtime matches the scripting reference on all current platforms.

**SCR-014 — Coroutines and Timers**

- Priority: Should
- Status: Confirmed
- Milestone: M2

Scripts should be able to suspend a coroutine for a duration, until the next frame, or until an event, and to schedule delayed callbacks.

*Verification:* A coroutine waits one second of game time, and pausing the game pauses the wait.

**SCR-015 — Script Reload State**

- Priority: Should
- Status: Confirmed
- Milestone: M1

On hot reload, the engine should restart each affected script and restore the current values of its Inspector-exposed properties. All other script state should be discarded.

*Verification:* After a reload during play, an exposed property keeps its current value, a local variable returns to its initial value, and old event subscriptions are removed.

---

# 9. Rendering Requirements (REN)

## 9.1 Rendering Fundamentals

**REN-001 — 2D Rendering System**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The engine shall provide a 2D rendering system capable of rendering game objects and visual assets.

*Verification:* Reference images match on all current platforms within a set tolerance.

**REN-002 — Texture Management**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The rendering system shall support loading and managing textures.

*Verification:* Textures load, are shared between sprites, and are released when unused.

**REN-003 — Sprite Rendering**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The engine shall provide SpriteRenderer functionality for rendering sprites associated with GameObjects.

*Verification:* Sprites render with region, tint, transparency, and flipping.

**REN-004 — Transform Integration**

- Priority: Must
- Status: Confirmed
- Milestone: M0

Rendered objects shall support position, rotation, and scale through their transforms.

*Verification:* A rotated and scaled child sprite renders at the expected position.

**REN-030 — Sprite Batching**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The renderer shall combine compatible sprites into shared draw calls without changing their visible order.

*Verification:* 10,000 sprites sharing one texture use fewer than 10 draw calls.

**REN-035 — Automatic Texture Packing**

- Priority: Should
- Status: Confirmed
- Milestone: M1

The engine should automatically pack small images into shared textures when they are loaded, without requiring developers to build texture atlases by hand.

*Verification:* 10,000 overlapping sprites using 64 small images in mixed order use fewer than 10 draw calls.

**REN-005 — Rendering Layers**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The engine shall support ordered rendering layers and a configurable sort order for sprites within each layer.

*Verification:* Overlapping sprites draw in the configured layer and order.

**REN-032 — Y-Sorting**

- Priority: Should
- Status: Confirmed
- Milestone: M3

The engine should support sorting sprites within a layer by vertical position, using a configurable sort point per sprite.

*Verification:* A character passes correctly behind and in front of a tree as it moves vertically.

**REN-006 — 2D Cameras**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The engine shall provide configurable 2D cameras.

*Verification:* Moving the camera shifts the view without changing world positions.

**REN-007 — Camera Following**

- Priority: Should
- Status: Confirmed
- Milestone: M0

The camera system should support following GameObjects.

*Verification:* The camera follows the player in the sample level.

**REN-008 — Camera Smoothing**

- Priority: Should
- Status: Confirmed
- Milestone: M2

The camera system should support smoothing and configurable follow behavior.

*Verification:* Smoothing behaves the same at 30, 60, and 144 FPS.

**REN-009 — Camera Effects**

- Status: Retired

Withdrawn. Camera effects are not needed.

**REN-033 — Camera View Controls**

- Priority: Must
- Status: Confirmed
- Milestone: M2

Cameras shall support zoom, rotation, and configurable movement bounds.

*Verification:* The view never shows areas outside the bounds at any supported zoom level.

**REN-031 — Game Resolution and Scaling**

- Priority: Must
- Status: Confirmed
- Milestone: M2

A project shall be able to define a reference resolution and choose how it fits the window: letterbox, expand, or integer scaling for pixel art.

*Verification:* Each mode displays correctly at 16:9, 16:10, and 21:9, and integer mode keeps source pixels uniform in size.

## 9.2 Animation and Visual Effects

**REN-010 — Sprite Animation**

- Status: Retired

Merged into ANI-002.

**REN-011 — Sprite Sorting**

- Status: Retired

Merged into REN-005.

**REN-012 — Particle Systems**

- Priority: Should
- Status: Confirmed
- Milestone: M3

The engine should support 2D particle effects.

*Verification:* An emitter configured in the editor plays in the game.

**REN-013 — Text Rendering**

- Priority: Must
- Status: Confirmed
- Milestone: M2

The engine shall support rendering text in game scenes.

*Verification:* Text renders at several sizes with correct alignment and wrapping.

**REN-034 — Unicode Text**

- Priority: Must
- Status: Confirmed
- Milestone: M2

Text rendering shall accept UTF-8 and support font fallback for missing glyphs.

*Verification:* A string mixing Latin, Cyrillic, and Japanese renders with configured fallback fonts.

## 9.3 Tilemaps

**REN-014 — Tilemap Support**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The engine shall support tile-based maps in addition to individually placed sprites.

*Verification:* The sample level renders and collides from a tilemap.

**REN-015 — Multiple Tilemap Layers**

- Priority: Should
- Status: Confirmed
- Milestone: M1

The engine should support multiple tilemap layers.

*Verification:* Background, main, and foreground tile layers render in order.

**REN-016 — Tilesets**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The engine shall support reusable tilesets and tile definitions.

*Verification:* Two tilemaps share one tileset.

**REN-017 — Tile Metadata**

- Priority: Should
- Status: Confirmed
- Milestone: M2

Tiles should support metadata and custom properties.

*Verification:* A script reads a custom property from the tile at a given position.

**REN-018 — Tile Animation**

- Status: Retired

Withdrawn. Animated tiles are not needed.

**REN-019 — Tile Collision**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The engine shall support collision configuration for tiles.

*Verification:* Solid tiles block the player, and non-solid tiles do not.

**REN-020 — Large Tilemap Optimization**

- Priority: Should
- Status: Confirmed
- Milestone: M2

The engine should optimize rendering of large tilemaps through visibility culling or equivalent techniques.

*Verification:* A 1,000 by 1,000 tile map meets the frame rate target in NFR-003.

**REN-021 — Tiled Compatibility**

- Priority: Should
- Status: Confirmed
- Milestone: M3

The engine should support importing maps created using the Tiled map editor.

*Verification:* A Tiled map with several layers and object properties imports correctly.

**REN-022 — Isometric Tilemaps**

- Status: Retired

Withdrawn. Isometric tilemaps are not needed.

## 9.4 Advanced Graphics

**REN-023 — Custom Shaders**

- Priority: Should
- Status: Confirmed
- Milestone: M3

The engine should allow games to supply custom shaders for sprites and full-screen effects. Shader import is covered by REN-029.

*Verification:* A game applies a custom shader to one sprite and one full-screen effect.

**REN-024 — 2D Lighting**

- Priority: Should
- Status: Confirmed
- Milestone: M3

The engine should support 2D point and ambient lighting.

*Verification:* A scene renders several colored point lights over ambient light.

**REN-025 — Shadows and Normal Maps**

- Status: Retired

Withdrawn. Shadows and normal maps are not needed.

**REN-026 — Post-Processing**

- Status: Retired

Withdrawn. Post-processing chains are not needed.

**REN-027 — Rendering Backend**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The engine shall render through SDL_GPU, behind an engine-owned 2D renderer interface.

*Verification:* The renderer runs on Direct3D 12 or Vulkan on Windows, and Vulkan on Linux.

**REN-028 — Shader Compilation**

- Priority: Must
- Status: Confirmed
- Milestone: M0

Engine shaders shall be authored in HLSL and compiled at build time to every format required by the supported platforms.

*Verification:* A clean build produces every shader format from the HLSL sources, and each format loads on its platform.

**REN-029 — Custom Shader Import**

- Priority: Should
- Status: Confirmed
- Milestone: M3

The editor should compile user shaders on import, report errors with file and line number, and include the required formats in exported games.

*Verification:* A broken shader reports the correct file and line, and an exported game contains the formats it needs.

---

# 10. Physics Requirements (PHY)

**PHY-001 — Physics Integration**

- Status: Retired

Merged into TEC-003.

**PHY-002 — Physics Abstraction**

- Priority: Must
- Status: Confirmed
- Milestone: M0

Physics functionality shall be exposed through engine-owned abstractions rather than requiring gameplay code to depend directly on Box2D types.

*Verification:* The automated check in ARC-004 finds no Box2D types in public headers or Lua bindings.

**PHY-003 — Rigidbody Component**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The engine shall provide a Rigidbody component for physics-driven GameObjects.

*Verification:* A GameObject with a Rigidbody falls under gravity.

**PHY-004 — Collider Component**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The engine shall provide collider components for defining collision geometry.

*Verification:* Box, circle, capsule, and polygon colliders are available.

**PHY-005 — Body Types**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The physics system shall support dynamic, static, and kinematic bodies.

*Verification:* Each body type responds to forces and collisions as documented.

**PHY-006 — Collision Detection**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The physics system shall detect collisions between supported physics objects.

*Verification:* A fast-moving body does not pass through a thin static wall.

**PHY-007 — Trigger Detection**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The physics system shall support trigger or sensor interactions that do not produce ordinary physical collision response.

*Verification:* A trigger reports entry and exit without affecting movement.

**PHY-008 — Physics Events**

- Priority: Must
- Status: Confirmed
- Milestone: M0

Collision and trigger interactions shall be exposed through engine-level events.

*Verification:* C++ and Lua subscribers receive begin and end events with both objects identified.

**PHY-009 — Physics Materials**

- Priority: Should
- Status: Confirmed
- Milestone: M1

The physics system should support configurable material properties such as friction and restitution.

*Verification:* Changing friction and restitution in the Inspector changes behavior.

**PHY-010 — Forces and Impulses**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The physics API shall support applying forces and impulses to physics bodies.

*Verification:* An impulse produces the expected velocity change for a known mass.

**PHY-011 — Physics Queries**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The physics system shall support raycasts and other relevant spatial queries.

*Verification:* Ray, overlap, and shape queries return expected hits in a test scene.

**PHY-012 — Fixed Timestep**

- Priority: Must
- Status: Confirmed
- Milestone: M0

Physics simulation shall execute using a fixed timestep independent of rendering frequency.

*Verification:* A simulation gives the same result when rendering at 30 FPS and at 144 FPS.

**PHY-013 — Transform Synchronization**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The engine shall define synchronization between physics simulation transforms and GameObject transforms.

*Verification:* The documentation states which system owns the transform for each body type, and tests confirm it.

**PHY-014 — Render Interpolation**

- Priority: Should
- Status: Confirmed
- Milestone: M0

The engine should support transform interpolation for rendering between physics updates.

*Verification:* Motion appears smooth at 144 FPS with a 60 Hz fixed step.

**PHY-015 — Character Controllers**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The engine shall provide a character controller that is independent of ordinary rigid-body simulation. Box2D's geometric character mover shall be evaluated before a custom solver is written.

*Verification:* The sample player runs, jumps, and lands using the character controller.

**PHY-016 — Ground Detection**

- Priority: Must
- Status: Confirmed
- Milestone: M0

Character controllers shall support detecting ground contact and other relevant movement conditions.

*Verification:* Ground, wall, and ceiling contact are reported correctly in a test level.

**PHY-017 — Physics Debug Visualization**

- Priority: Should
- Status: Confirmed
- Milestone: M0

The engine should provide visualization of physics bodies, colliders, contacts, and other relevant simulation state, both in the editor and in development builds.

*Verification:* Collider outlines can be toggled while the game runs.

**PHY-018 — Collision Layers and Masks**

- Priority: Must
- Status: Confirmed
- Milestone: M0

Colliders shall be assignable to named collision layers, with configurable rules for which layers interact. Physics queries shall accept the same filters.

*Verification:* Two layers configured not to interact pass through each other, and filtered queries ignore excluded layers.

**PHY-019 — One-Way Platforms**

- Priority: Must
- Status: Confirmed
- Milestone: M2

The engine shall support platforms that block movement from one side only, for both rigid bodies and character controllers.

*Verification:* A character jumps up through a platform, lands on it, and can drop down through it.

**PHY-020 — Slope Handling**

- Priority: Must
- Status: Confirmed
- Milestone: M2

Character controllers shall support a configurable maximum walkable slope and shall stay grounded when walking down walkable slopes.

*Verification:* A character walks up and down a walkable slope without losing ground contact and slides on a steeper one.

**PHY-021 — Continuous Tile Collision**

- Priority: Must
- Status: Confirmed
- Milestone: M0

Bodies and character controllers shall move across adjacent solid tiles without catching on the seams between them.

*Verification:* A character and a sliding box cross 100 adjacent tiles at constant speed with no unexpected contacts.

**PHY-022 — Moving Platforms**

- Priority: Must
- Status: Confirmed
- Milestone: M2

Character controllers shall be carried by moving and rotating bodies that they stand on.

*Verification:* A character that gives no movement input keeps its place on platforms that move sideways, move up and down, and rotate.

---

# 11. Input Requirements (INP)

**INP-001 — Keyboard Input**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The engine shall support keyboard input.

*Verification:* Key press, hold, and release are detected on all current platforms.

**INP-002 — Mouse Input**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The engine shall support mouse buttons and pointer movement.

*Verification:* Buttons, wheel, and position are reported, including position in world coordinates.

**INP-003 — Gamepad Input**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The engine shall support gamepad input.

*Verification:* The sample game is playable with a gamepad.

**INP-004 — Analog Input**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The input system shall support analog values from supported devices.

*Verification:* Stick and trigger values are reported with a configurable dead zone.

**INP-005 — Gamepad Hotplugging**

- Priority: Should
- Status: Confirmed
- Milestone: M2

The input system should support connecting and disconnecting gamepads while the application is running.

*Verification:* Disconnecting and reconnecting a gamepad during play restores control.

**INP-006 — Logical Actions**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The input system shall provide logical actions that abstract physical device inputs.

*Verification:* A script reads "jump" without referring to a device or key.

**INP-007 — Configurable Bindings**

- Priority: Must
- Status: Confirmed
- Milestone: M2

Users shall be able to configure bindings between logical actions and physical inputs.

*Verification:* A binding changed at runtime takes effect immediately and persists after a restart.

**INP-008 — Input Contexts**

- Priority: Should
- Status: Confirmed
- Milestone: M2

The engine should support input contexts or maps for different gameplay states.

*Verification:* Opening a menu switches to the menu's input context, and closing it restores gameplay input.

**INP-009 — Input Prioritization**

- Priority: Should
- Status: Confirmed
- Milestone: M2

The input system should support prioritization or consumption of input events by different systems.

*Verification:* Input consumed by a higher-priority context does not reach lower ones.

**INP-010 — Several Players**

- Priority: Should
- Status: Confirmed
- Milestone: M4

Several players should be able to play on one computer. A game should be able to assign each gamepad, and the keyboard with the mouse, to a player, to read the actions of one player, and to limit menus to one player. A player who loses a gamepad should keep their place.

*Verification:* Two gamepads control two characters separately. A player whose gamepad is removed and connected again continues with the same character.

---

# 12. Audio Requirements (AUD)

**AUD-001 — Audio Playback**

- Priority: Must
- Status: Confirmed
- Milestone: M2

The engine shall support playing sound effects and music.

*Verification:* Sound effects and music play on all current platforms.

**AUD-002 — Multiple Audio Sources**

- Priority: Must
- Status: Confirmed
- Milestone: M2

The audio system shall support multiple simultaneous audio sources.

*Verification:* 32 sources play at once without audible dropouts.

**AUD-003 — Playback Control**

- Priority: Must
- Status: Confirmed
- Milestone: M2

Audio playback shall support play, pause, resume, and stop operations.

*Verification:* Each operation works, and resume continues from the paused position.

**AUD-004 — Looping**

- Priority: Must
- Status: Confirmed
- Milestone: M2

The audio system shall support looping audio playback.

*Verification:* A seamless source file loops without an audible gap.

**AUD-005 — Volume Control**

- Priority: Must
- Status: Confirmed
- Milestone: M2

The audio system shall support volume control for individual sources.

*Verification:* Volume changes apply to one source without affecting others.

**AUD-006 — Audio Groups**

- Priority: Should
- Status: Confirmed
- Milestone: M2

The audio system should support audio buses or groups for centralized volume management.

*Verification:* Lowering the music group leaves sound effects unchanged.

**AUD-007 — Fading**

- Priority: Should
- Status: Confirmed
- Milestone: M2

The audio system should support fading and transitions.

*Verification:* Music crossfades between two tracks over a set time.

**AUD-008 — Spatial Audio**

- Priority: Should
- Status: Confirmed
- Milestone: M3

The audio system should support 2D spatial audio, including distance-based attenuation and positioning.

*Verification:* A source's volume and panning change as it moves relative to the listener.

**AUD-009 — Audio Streaming**

- Priority: Should
- Status: Confirmed
- Milestone: M2

The audio system should support streaming larger audio files.

*Verification:* A ten-minute track plays without being fully decoded into memory.

---

# 13. Animation Requirements (ANI)

**ANI-001 — Animation Component**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The engine shall provide an animation component or equivalent animation interface.

*Verification:* An animation component plays a clip on a SpriteRenderer.

**ANI-002 — Frame-Based Animation**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The animation system shall support frame-based 2D sprite animations.

*Verification:* A clip with different frame durations plays with correct timing.

**ANI-003 — Animation Playback**

- Priority: Must
- Status: Confirmed
- Milestone: M0

Animations shall support configurable playback speed and looping.

*Verification:* Speed and looping can be changed from Lua.

**ANI-004 — Animation States**

- Priority: Should
- Status: Confirmed
- Milestone: M2

The animation system should support animation states and transitions.

*Verification:* A character moves between idle, run, and jump states based on parameters.

**ANI-005 — Animation Events**

- Priority: Should
- Status: Confirmed
- Milestone: M2

The animation system should support events or callbacks triggered during animation playback.

*Verification:* A footstep callback fires once per configured frame, even when frames are skipped.

**ANI-006 — Skeletal Animation**

- Status: Retired

Withdrawn. Skeletal animation is not needed.

---

# 14. UI Requirements (UI)

**UI-001 — In-Game UI System**

- Priority: Must
- Status: Confirmed
- Milestone: M2

The engine shall provide a system for creating and displaying in-game user interfaces.

*Verification:* The M2 sample game has a main menu, a pause menu, and an in-game display.

**UI-002 — Text and Image Elements**

- Priority: Must
- Status: Confirmed
- Milestone: M2

The UI system shall support text and image elements.

*Verification:* Text and images appear above the game world regardless of camera movement.

**UI-003 — Interactive Elements**

- Priority: Must
- Status: Confirmed
- Milestone: M2

The UI system shall support interactive elements such as buttons.

*Verification:* A button shows normal, hover, pressed, and disabled states and calls a Lua function.

**UI-004 — Mouse Interaction**

- Priority: Must
- Status: Confirmed
- Milestone: M2

The UI system shall support mouse-based interaction.

*Verification:* Clicks reach only the topmost interactive element.

**UI-005 — Controller Navigation**

- Priority: Should
- Status: Confirmed
- Milestone: M2

The UI system should support navigation using gamepad or controller input.

*Verification:* The sample menus are fully usable with a gamepad.

**UI-006 — Layout and Anchoring**

- Priority: Must
- Status: Confirmed
- Milestone: M2

The UI system shall support layout and anchoring mechanisms.

*Verification:* Elements anchored to corners and edges stay in place when the window is resized.

**UI-007 — Resolution Independence**

- Priority: Must
- Status: Confirmed
- Milestone: M2

The UI system shall support adapting layouts to different screen resolutions and aspect ratios.

*Verification:* The sample menus remain usable at 1280x720, 2560x1440, and 3440x1440.

**UI-008 — Input Separation**

- Priority: Must
- Status: Confirmed
- Milestone: M2

The engine shall provide a mechanism for separating UI input from gameplay input.

*Verification:* Clicking a button does not also trigger a gameplay action.

**UI-009 — Localization**

- Priority: Should
- Status: Confirmed
- Milestone: M3

The engine should support string tables per language and changing the active language at runtime.

*Verification:* Changing language updates visible text without a restart, and missing strings are logged.

**UI-010 — Text Input**

- Priority: Should
- Status: Confirmed
- Milestone: M3

The UI system should provide a text field with input method editor (IME) support.

*Verification:* A Japanese name can be entered using an input method editor.

---

# 15. Resource and Asset Management Requirements (RES)

**RES-001 — External Assets**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The engine shall support assets stored externally to the engine executable during development.

*Verification:* A changed asset file is used the next time the game runs, without rebuilding the engine.

**RES-002 — Asset Types**

- Priority: Must
- Status: Confirmed
- Milestone: M2

The resource system shall support textures, audio files, fonts, scripts, scenes, prefabs, and other required game assets.

*Verification:* Each listed asset type loads through the resource system.

**RES-003 — Resource Handles**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The engine shall provide resource handles or equivalent references for loaded resources.

*Verification:* A handle to an unloaded resource reports invalid rather than crashing.

**RES-004 — Resource Caching**

- Priority: Should
- Status: Confirmed
- Milestone: M0

The resource system should cache loaded resources to avoid unnecessary duplicate loading.

*Verification:* Requesting the same texture twice loads it once.

**RES-005 — Resource Lifecycle**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The resource system shall provide mechanisms for resource loading, unloading, and lifetime management.

*Verification:* Resource counts return to their starting value after a scene is unloaded.

**RES-006 — Asynchronous Resource Loading**

- Priority: Should
- Status: Confirmed
- Milestone: M2

The resource system should support asynchronous loading and preparation where appropriate.

*Verification:* Assets can be requested in the background, with progress and completion reported.

**RES-007 — Stable Asset References**

- Priority: Must
- Status: Confirmed
- Milestone: M0

Assets referenced by serialized scenes and prefabs shall use stable identifiers or equivalent references.

*Verification:* Renaming an asset together with its metadata does not break references to it.

**RES-008 — Logical Asset Paths**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The engine shall support logical asset paths independent of the physical location of assets.

*Verification:* A project moved to another folder or platform loads without changes.

**RES-009 — Virtual Filesystem**

- Priority: Should
- Status: Confirmed
- Milestone: M2

The engine should provide a virtual filesystem abstraction for accessing resources from different sources.

*Verification:* The same game runs from loose files and from an archive without code changes.

**RES-010 — Asset Packaging**

- Priority: Should
- Status: Confirmed
- Milestone: M2

The engine should support optional asset packaging or archives for game distribution.

*Verification:* An exported game can store its assets in archives.

**RES-011 — Asset Validation**

- Priority: Should
- Status: Confirmed
- Milestone: M1

The engine should detect missing, invalid, or incompatible assets and report meaningful errors.

*Verification:* A missing texture shows a placeholder and logs the asset and its referrer.

**RES-012 — Asset Import Settings**

- Priority: Must
- Status: Confirmed
- Milestone: M1

Each imported asset shall have a stable identifier and persistent import settings stored alongside it in the project.

*Verification:* Changing a texture's filter setting persists and is applied on import.

**RES-013 — Reimport on Change**

- Priority: Should
- Status: Confirmed
- Milestone: M1

The editor should detect changed source assets and reimport them without a restart.

*Verification:* Saving an image in an external program updates it in the open scene.

---

# 16. Serialization and Persistence Requirements (DAT)

**DAT-001 — Scene Serialization**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The engine shall support serializing and deserializing scenes.

*Verification:* Saving, loading, and saving again gives identical files.

**DAT-002 — GameObject Serialization**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The engine shall support serializing GameObject identity, names, active state, and hierarchy information as appropriate.

*Verification:* Identity, name, active state, and hierarchy match after a round trip.

**DAT-003 — Component Serialization**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The engine shall support serializing component data and configurable properties.

*Verification:* Every built-in component passes a round-trip test.

**DAT-004 — Prefab Serialization**

- Priority: Must
- Status: Confirmed
- Milestone: M2

The engine shall support serializing and loading prefab assets.

*Verification:* A prefab with overridden instances passes a round-trip test.

**DAT-005 — Reference Serialization**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The serialization system shall preserve valid references between GameObjects, components, and assets.

*Verification:* References between objects and to assets still resolve after a round trip.

**DAT-006 — Versioned Serialization**

- Priority: Must
- Status: Confirmed
- Milestone: M0

Serialized data shall include version information or an equivalent mechanism for identifying its format version.

*Verification:* Every file has a format version, and newer unsupported versions are rejected clearly.

**DAT-007 — Data Migration**

- Priority: Should
- Status: Confirmed
- Milestone: M2

The engine should support migrating older serialized data to newer formats.

*Verification:* A scene from the previous format version loads and is upgraded on save.

**DAT-008 — Save Data**

- Priority: Must
- Status: Confirmed
- Milestone: M2

The engine shall provide mechanisms for games to persist and restore runtime game state.

*Verification:* The sample game restores progress after a restart, using the platform's user data folder.

**DAT-009 — Format Independence**

- Priority: Should
- Status: Confirmed
- Milestone: M1

The engine's serialization interfaces should be independent of the underlying serialization format.

*Verification:* Component serialization code contains no references to JSON.

**DAT-010 — Serialization Format Selection**

- Priority: Must
- Status: Confirmed
- Milestone: M0

Scenes and prefabs shall be stored as JSON. The scene and prefab formats shall accommodate property overrides and nested prefabs from their first version.

Project configuration and save data shall also start as JSON, with binary formats considered later for packaging.

*Verification:* The JSON schema for scenes and prefabs is documented and includes override and nesting fields.

---

# 17. Runtime Requirements (RUN)

**RUN-001 — Centralized Game Loop**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The engine shall provide a centralized runtime game loop.

*Verification:* The editor and the standalone runtime use the same loop implementation.

**RUN-002 — Variable Update**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The runtime shall support variable-timestep updates for appropriate gameplay and presentation operations.

*Verification:* Scripts receive the elapsed time, and movement speed does not depend on frame rate.

**RUN-003 — Fixed Update**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The runtime shall support fixed-timestep updates for physics and other time-sensitive simulation operations.

*Verification:* The number of fixed steps matches elapsed time, with a limit on catch-up steps after a stall.

**RUN-004 — Execution Ordering**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The engine shall define a documented execution order for lifecycle callbacks and runtime subsystems. The order for each frame is:

1. Poll input and update logical actions.
2. Run OnStart for newly enabled components.
3. For each pending fixed step: run OnFixedUpdate, step physics, then deliver physics events.
4. Run OnUpdate.
5. Advance animation, then update cameras.
6. Apply deferred object creation and destruction.
7. Resolve world transforms, interpolate, and render.

*Verification:* An automated test records the frame phases and matches the documented order.

**RUN-005 — Pause and Resume**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The runtime shall support pausing and resuming game execution.

*Verification:* Pausing stops gameplay time, and marked objects can continue updating.

**RUN-006 — Application Focus**

- Priority: Should
- Status: Confirmed
- Milestone: M2

The runtime should handle application focus changes and related lifecycle events.

*Verification:* Losing focus releases held input and can optionally pause the game.

**RUN-007 — Deferred Object Operations**

- Priority: Should
- Status: Confirmed
- Milestone: M0

The engine should provide safe mechanisms for deferring GameObject and component creation or destruction when immediate structural changes are unsafe.

*Verification:* An object destroyed during its own update causes no crash and is gone by the next frame.

**RUN-008 — Fullscreen Switching**

- Priority: Should
- Status: Confirmed
- Milestone: M3

Scripts should be able to switch a running game between a window and the full screen, and to ask which of them is active.

*Verification:* An option in the sample game fills the screen without a title bar, goes back to a window, and is remembered after a restart.

**RUN-009 — Cursor Visibility**

- Priority: Should
- Status: Confirmed
- Milestone: M3

A project should be able to show the mouse cursor always, never, or only while the mouse is used, and scripts should be able to change this at any time.

*Verification:* The cursor of the sample game is hidden in a level and visible in its menus.

**RUN-010 — Vertical Sync**

- Priority: Should
- Status: Confirmed
- Milestone: M4

Scripts should be able to turn vertical sync on and off while a game runs, and to ask whether it is on.

*Verification:* An option in the sample game switches it without a restart, and is remembered after a restart.

**RUN-011 — Frame Rate Limit**

- Priority: Should
- Status: Confirmed
- Milestone: M4

A project should be able to limit the frame rate, and scripts should be able to change or remove the limit while the game runs. The limit never changes the speed of the game.

*Verification:* With a limit of 120, a game without vertical sync stays at 120 FPS, and its objects move as far as without a limit.

---

# 18. Navigation Requirements (NAV)

**NAV-001 — Grid Pathfinding**

- Priority: Should
- Status: Confirmed
- Milestone: M3

The engine should provide pathfinding over tilemap grids with configurable per-tile movement costs.

*Verification:* Paths avoid blocked tiles and prefer cheaper terrain in a test map.

**NAV-002 — Pathfinding from Scripts**

- Priority: Should
- Status: Confirmed
- Milestone: M3

Lua scripts should be able to request paths and receive the result without blocking the frame.

*Verification:* 100 path requests in one frame do not cause a frame to exceed 33 ms on the reference machine.

---

# 19. Development and Debugging Requirements (DBG)

**DBG-001 — Centralized Logging**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The engine shall provide a centralized logging system.

*Verification:* Messages have a severity, category, and timestamp, and are written to a file.

**DBG-002 — Error Reporting**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The engine shall report runtime and development errors with sufficient context to help identify their causes.

*Verification:* A failed asset load names the asset, the reason, and what requested it.

**DBG-003 — Physics Visualization**

- Status: Retired

Merged into PHY-017.

**DBG-004 — Runtime Statistics**

- Priority: Should
- Status: Confirmed
- Milestone: M1

The editor should display relevant runtime performance statistics.

*Verification:* The editor shows frame time, draw calls, and object counts while the game runs.

**DBG-005 — Profiling**

- Priority: Should
- Status: Confirmed
- Milestone: M2

The engine should provide profiling capabilities for identifying performance bottlenecks.

*Verification:* A capture shows time spent per frame phase and per script.

**DBG-006 — Resource Diagnostics**

- Priority: Should
- Status: Confirmed
- Milestone: M2

The engine should provide diagnostic information about resource usage and loading failures.

*Verification:* A report lists loaded resources with their memory use and reference counts.

**DBG-007 — Script Diagnostics**

- Status: Retired

Merged into SCR-009.

**DBG-008 — Automated Testing Support**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The project shall provide infrastructure for automated testing of engine functionality.

*Verification:* Simulation tests run without a window or GPU.

---

# 20. Build and Distribution Requirements (BLD)

**BLD-001 — Development Builds**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The project shall support development builds with debugging functionality.

*Verification:* Development builds include assertions, logging, and debug drawing.

**BLD-002 — Release Builds**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The project shall support optimized release builds.

*Verification:* Release builds exclude development-only features and pass the test suite.

**BLD-003 — Native Distribution**

- Priority: Must
- Status: Confirmed
- Milestone: M2

The engine shall support distributing games as native desktop applications.

*Verification:* The M2 sample game is distributed as a native application on each platform.

**BLD-004 — Runtime Dependencies**

- Priority: Must
- Status: Confirmed
- Milestone: M2

The distribution process shall handle required runtime dependencies.

*Verification:* Exported games include every library they need, and third-party license notices.

**BLD-005 — Asset Distribution**

- Priority: Must
- Status: Confirmed
- Milestone: M2

The distribution process shall include or package all assets required for the game to execute.

*Verification:* An exported game runs with the original project folder removed.

**BLD-006 — Automated Builds**

- Priority: Should
- Status: Confirmed
- Milestone: M0

The project should support automated builds for its target platforms through CI/CD.

*Verification:* Every change is built and tested on all current platforms.

**BLD-007 — macOS Signing and Notarization**

- Status: Retired

Withdrawn. macOS is no longer a target platform (DEC-069).

**BLD-008 — Downloads**

- Priority: Should
- Status: Confirmed
- Milestone: M4

Each release of the engine should offer programs that are ready to use on all current platforms, so that making a game does not require building the engine.

*Verification:* A download of the latest release is unpacked on a machine without build tools. The editor starts, and a sample is played and exported.

**BLD-009 — Semantic Versions**

- Priority: Should
- Status: Confirmed
- Milestone: M4

The engine should follow Semantic Versioning, so that the version tells whether an update can break a game. The programs should show their version.

*Verification:* A release whose tag does not fit the version of the engine is refused.

---

# 21. Testing Requirements (TST)

**TST-001 — Unit Testing**

- Priority: Must
- Status: Confirmed
- Milestone: M0

Core engine modules shall have unit tests covering their independently testable functionality.

*Verification:* Core modules have unit tests that run in CI.

**TST-002 — Integration Testing**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The project shall provide integration tests for interactions between major engine subsystems.

*Verification:* Tests cover physics with transforms, Lua with components, and scenes with resources.

**TST-003 — Cross-Platform Testing**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The engine shall be tested on Windows and Linux.

*Verification:* The full automated suite passes on all current platforms before each milestone is completed.

**TST-004 — Serialization Testing**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The serialization system shall be tested for data integrity, references, and compatibility across supported versions.

*Verification:* Tests cover round trips, invalid files, and files from earlier versions once they exist.

**TST-005 — Runtime Testing**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The engine shall include tests for GameObject lifecycle, component behavior, scene management, and runtime execution.

*Verification:* Automated tests cover each listed area.

**TST-006 — Test Framework Selection**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The project shall use Catch2 as its C++ testing framework.

*Verification:* The first test target builds and runs in CI.

---

# 22. Non-Functional Requirements (NFR)

## 22.1 Maintainability

**NFR-001 — Modular Maintainability**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The architecture shall allow individual subsystems to be developed, tested, and maintained independently where appropriate.

*Verification:* Each subsystem's tests can be built and run separately.

**NFR-002 — Extensibility**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The engine shall provide mechanisms for extending functionality through new components and engine modules.

*Verification:* A sample external module adds a component without changes to engine source.

## 22.2 Performance

**NFR-003 — Rendering Performance**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The renderer shall sustain 120 FPS with 10,000 visible sprites on the reference machine, and 60 FPS on the low-end test machine. Both machines are tracked in DEC-015.

*Verification:* A benchmark scene records 99th-percentile frame time under 8.3 ms on the reference machine. The low-end machine is checked from M2, with a limit of 16.6 ms.

**NFR-004 — Runtime Performance**

- Priority: Must
- Status: Confirmed
- Milestone: M0

The runtime shall sustain 120 FPS with 1,000 active physics bodies and 500 GameObjects running Lua update callbacks on the reference machine, and 60 FPS on the low-end test machine.

*Verification:* A benchmark scene records 99th-percentile frame time under 8.3 ms on the reference machine. The low-end machine is checked from M2, with a limit of 16.6 ms.

**NFR-005 — Resource Efficiency**

- Priority: Should
- Status: Confirmed
- Milestone: M2

The engine should manage memory and resources efficiently, avoiding unnecessary duplication and allocations during normal runtime operation.

*Verification:* The core loop makes no heap allocations per frame in a steady-state benchmark, excluding script allocations.

## 22.3 Reliability

**NFR-006 — Error Containment**

- Priority: Must
- Status: Confirmed
- Milestone: M0

An error in a gameplay script shall not terminate the editor or the game process, and shall not prevent unrelated scripts from running.

*Verification:* A script that throws an error every frame leaves the rest of the scene running.

**NFR-007 — Data Integrity**

- Priority: Must
- Status: Confirmed
- Milestone: M1

Writing a scene, prefab, or save file shall never leave a partially written file in place of a valid one. Invalid files shall be rejected with an error rather than partially loaded.

*Verification:* Killing the process during a save leaves the previous file intact.

## 22.4 Usability

**NFR-008 — Editor Usability**

- Priority: Must
- Status: Confirmed
- Milestone: M1

The visual editor shall provide an accessible workflow for common game development tasks without requiring users to implement everything through C++.

*Verification:* A new user following the tutorial has a controllable character on screen within 30 minutes.

**NFR-009 — Documentation**

- Priority: Must
- Status: Confirmed
- Milestone: M2

The project shall provide documentation for engine usage, editor workflows, scripting APIs, and architecture.

*Verification:* A user can build the tutorial game using only the published documentation.

---

# 23. Assistant Requirements (AST)

An assistant is an AI program that works on a project on behalf of its user.

**AST-001 — Assistant Access**

- Priority: Must
- Status: Confirmed
- Milestone: M4

The engine shall include a program that gives AI assistants access to one project through the Model Context Protocol, on Windows and Linux.

*Verification:* A test program that speaks the protocol connects, lists the tools, and uses each of them on both platforms.

**AST-002 — Reading a Project**

- Priority: Must
- Status: Confirmed
- Milestone: M4

An assistant shall be able to read the scenes, prefabs, objects, components, assets, and settings of a project.

*Verification:* For both sample games, what the tools report matches the files.

**AST-003 — Editing a Project**

- Priority: Must
- Status: Confirmed
- Milestone: M4

An assistant shall be able to edit scenes, prefabs, tilemaps, and assets with the same commands and checks as the editor.

*Verification:* A scene edited with the tools is byte for byte the same as one edited with the editor's commands. A change with a mistake in it changes nothing, and says why.

**AST-004 — Undo**

- Priority: Must
- Status: Confirmed
- Milestone: M4

Each edit shall be one step that can be undone. If someone else changed the file since, it shall not be overwritten.

*Verification:* Undoing all steps restores every file. An edit or undo after a change by another program is refused and leaves that change intact.

**AST-005 — Trying the Game**

- Priority: Must
- Status: Confirmed
- Milestone: M4

An assistant shall be able to run the game without a window, supply input, and read objects and the log.

*Verification:* A test finishes the first level of Good Boy using only the tools, and two runs with the same input give the same result.

**AST-006 — Pictures**

- Priority: Must
- Status: Confirmed
- Milestone: M4

An assistant shall be able to get pictures of a scene and of the running game.

*Verification:* The pictures match the reference images of the same places. Without a usable graphics driver, a message says so, and all other tools still work.

**AST-007 — Limits**

- Priority: Must
- Status: Confirmed
- Milestone: M4

The tools shall read and write only inside the project folder, apart from the documentation of the engine. No tool shall start another program or use the network. A read-only option shall refuse every change.

*Verification:* Paths that lead outside are refused, also through links. With the read-only option, no asset, scene, or setting of the project changes.

**AST-008 — Reliability**

- Priority: Must
- Status: Confirmed
- Milestone: M4

A mistake in a request, a script that does not end, or a broken project file shall lead to an error message, and the program shall go on.

*Verification:* Tests send broken messages, unknown tools, wrong values, and a script with an endless loop. The next request works.

**AST-009 — Documentation for Assistants**

- Priority: Should
- Status: Confirmed
- Milestone: M4

An assistant should be able to search and read the manual and the scripting reference that belong to the installed version.

*Verification:* A search for each component finds its description, without an internet connection.

**AST-010 — Projects with C++ Modules**

- Priority: Should
- Status: Confirmed
- Milestone: M4

A game with its own C++ modules should get this program with the modules included, as it gets its own editor.

*Verification:* The program of `samples/cpp_module` describes and edits the component of its module.

---

# 24. Scope Exclusions

The following capabilities are outside the currently intended initial scope.

**SCP-001 — 3D Engine Functionality**

- Status: Deferred

The initial engine shall focus on 2D functionality. Full 3D rendering and physics are excluded.

**SCP-002 — Built-In Multiplayer**

- Status: Deferred

A built-in multiplayer and networking framework is not currently required.

**SCP-003 — Integrated IDE**

- Status: Deferred

A full integrated programming IDE is not currently required. External IDE integration is sufficient as a starting point.

**SCP-004 — Asset Creation Software**

- Status: Deferred

The engine is not intended to replace dedicated image, audio, or other asset creation applications.

**SCP-005 — Custom Programming Language**

- Status: Deferred

The engine will use Lua rather than introducing a custom gameplay programming language.

**SCP-006 — Console Platforms**

- Status: Deferred

Console platform support is not part of the current target platform requirements.

**SCP-007 — Animation Authoring Software**

- Status: Deferred

The engine is not intended to replace dedicated animation authoring applications. Configuring sprite animation clips in the editor remains in scope.

**SCP-008 — macOS**

- Status: Deferred

macOS is not a target platform for the engine, the editor, or exported games.

---

# 25. Decisions Register

Confirmed decisions are settled. Proposed decisions are the working assumption until reviewed. Open decisions must be resolved before the milestone shown. Retired decisions no longer apply.

| ID | Decision | Resolution or candidates | Status | Needed by |
|---|---|---|---|---|
| DEC-001 | Rendering backend | SDL_GPU behind an engine-owned renderer | Confirmed | M0 |
| DEC-002 | Graphics scope | Staged: sprites first, custom shaders and lighting in M3 | Confirmed | M3 |
| DEC-003 | Serialization formats | JSON for scenes, prefabs, configuration, and save data | Confirmed | M0 |
| DEC-004 | Reflection architecture | Explicit C++ property registration shared by Inspector, serializer, and Lua | Confirmed | M0 |
| DEC-005 | Editor UI framework | Dear ImGui with docking | Confirmed | M1 |
| DEC-006 | Prefab semantics | Format supports overrides and nesting from the start; overrides in M2, nesting in M3 | Confirmed | M0 |
| DEC-007 | Component lifecycle | Contract in OBJ-019 | Confirmed | M0 |
| DEC-008 | Component dependencies | Add missing requirements automatically; refuse unsafe removal | Confirmed | M1 |
| DEC-009 | System scheduling | Frame order in RUN-004 | Confirmed | M0 |
| DEC-010 | Scene reparenting | Preserve world transform by default | Confirmed | M1 |
| DEC-011 | Coordinate convention | World units, with a project-level pixels-per-unit setting | Confirmed | M0 |
| DEC-012 | Test framework | Catch2 | Confirmed | M0 |
| DEC-013 | C++ standard | C++20 | Confirmed | M0 |
| DEC-014 | Runtime/editor isolation | Play mode runs on a copy of the scene, discarded on stop | Confirmed | M1 |
| DEC-015 | Performance targets | Targets in NFR-003 and NFR-004. Reference machine: the Windows development PC with an AMD Ryzen 7 5700X3D and an AMD RX 9070. Low-end test machine: the developer's laptop with an AMD Ryzen 7 PRO 3700U, its Radeon Vega Mobile graphics, 16 GB of memory, and Linux Mint 22.3 Cinnamon (64-bit) | Confirmed | M0 |
| DEC-016 | Audio library | SDL_mixer (SDL3 version) | Confirmed | M2 |
| DEC-017 | Box2D version | Pinned to 3.2.0 | Confirmed | M0 |
| DEC-018 | Lua implementation | Standard Lua 5.4 | Confirmed | M0 |
| DEC-019 | Script state on hot reload | Restart the script and keep Inspector-exposed properties | Confirmed | M1 |
| DEC-020 | Cross-platform export | Current platform only at first | Confirmed | M2 |
| DEC-021 | JSON library | nlohmann/json, used only inside the reflection module | Confirmed | M0 |
| DEC-022 | macOS testing | Withdrawn, see DEC-069 | Retired | |
| DEC-023 | Mac hardware | Withdrawn, see DEC-069 | Retired | |
| DEC-024 | World axis direction | X points right and Y points up | Confirmed | M0 |
| DEC-025 | World units and angles | One world unit is one metre in physics. Angles are in degrees, counterclockwise, in properties, files, and Lua | Confirmed | M0 |
| DEC-026 | Image decoding | SDL's built-in PNG loader, which requires SDL 3.4.0 or later | Confirmed | M0 |
| DEC-027 | Shader compiler | SDL_shadercross, pinned to an exact commit because it has no tagged releases | Confirmed | M0 |
| DEC-028 | Font support in M0 | SER-005 is met by loading and checking a font file. Text is drawn from M2 (REN-013) | Confirmed | M0 |
| DEC-029 | Text rendering library | SDL_ttf | Confirmed | M2 |
| DEC-030 | OnCreate for objects created during play | Runs in step 6 of the frame (RUN-004). The object's handle is valid immediately | Confirmed | M0 |
| DEC-031 | Camera follow position | Cameras follow the interpolated position that will be drawn, not the raw physics position | Confirmed | M0 |
| DEC-032 | Character detection | Each character controller keeps a hidden kinematic body, so triggers and dynamic bodies can detect it | Confirmed | M0 |
| DEC-033 | Collision between characters | Character controllers do not block each other | Confirmed | M0 |
| DEC-034 | C++ error handling | Result values between modules, with no exceptions crossing a module boundary. Lua is compiled as C++ | Confirmed | M0 |
| DEC-035 | Script globals | Scripts cannot create or change global variables, and share code through require | Confirmed | M0 |
| DEC-036 | C++ game modules | Linked at build time, not loaded as plugins | Confirmed | M0 |
| DEC-037 | Open scenes | The editor has one scene open at a time | Confirmed | M1 |
| DEC-038 | Editing projects with C++ modules | The game's own CMake project builds an editor that includes its modules. Lua-only games use the standard editor | Confirmed | M1 |
| DEC-039 | Opening scripts | The system's default program, or a command set in the editor's preferences | Confirmed | M1 |
| DEC-040 | Texture packing | Small images are packed when loaded, not when imported | Confirmed | M1 |
| DEC-041 | Script property declaration | An ordered list in the script, so that the Inspector and files keep a fixed order | Confirmed | M1 |
| DEC-042 | Game code while editing | Game code runs only in play mode. The edited scene is shown without calling lifecycle callbacks, and built-in components must support this from M0 | Confirmed | M0 |
| DEC-043 | Detecting changed files | The editor compares file sizes and modification times once a second | Confirmed | M1 |
| DEC-044 | Deleted assets | Moved to a trash folder in the project, and removed for good after 30 days | Confirmed | M1 |
| DEC-045 | Tileset and animation editing | M1 includes simple editors for both, because SER-004 depends on them | Confirmed | M1 |
| DEC-046 | Undo history | One history for the project, cleared when another scene is opened | Confirmed | M1 |
| DEC-047 | Editor windows | Panels dock inside the main window and cannot become separate windows in M1 | Confirmed | M1 |
| DEC-048 | Renamed layers | The project file keeps the old name as an alias | Confirmed | M1 |
| DEC-049 | Audio formats | WAV and Ogg Vorbis | Confirmed | M2 |
| DEC-050 | Audio during a game pause | Pauses, except for groups that opt out. Music and UI do by default | Confirmed | M2 |
| DEC-051 | UI positioning | By distance inwards from the edge an element is anchored to | Confirmed | M2 |
| DEC-052 | UI in the world | Not supported in M2. Canvases always cover the screen | Confirmed | M2 |
| DEC-053 | Default resolution mode | Expand: a differently shaped window shows more of the world | Confirmed | M2 |
| DEC-054 | Camera in integer scaling | The camera height follows from the reference resolution, and zoom uses whole numbers | Confirmed | M2 |
| DEC-055 | Prefab instance changes | Instances can add and remove objects and components, as well as override properties | Confirmed | M2 |
| DEC-056 | Persistent object duplicates | Loading a scene skips a persistent object that still exists | Confirmed | M2 |
| DEC-057 | Save files | Readable JSON with a backup, not encrypted | Confirmed | M2 |
| DEC-058 | Archive format | One file, without compression or encryption | Confirmed | M2 |
| DEC-059 | Supported systems | Windows 10 22H2 or later, and 64-bit Linux with glibc 2.39 or later | Confirmed | M2 |
| DEC-060 | Library linking | Exported games link their libraries statically into one program file | Confirmed | M2 |
| DEC-061 | Tilemap storage | Text that groups repeated tiles. The scene and prefab formats become version 2 | Confirmed | M2 |
| DEC-062 | One-way platforms | Characters use a separate collision bit and query. To be prototyped before the rest of the platform work | Confirmed | M2 |
| DEC-063 | Animation state editing | Lists of states and transitions, without a diagram editor | Confirmed | M2 |
| DEC-064 | User manual | Markdown in the repository, without a website in M2 | Retired, replaced by DEC-090 | M2 |
| DEC-065 | M2 sample game | A three-level platformer with original art and sound | Confirmed | M2 |
| DEC-066 | Windows signing | Exported Windows games are not signed by the engine in M2 | Confirmed | M2 |
| DEC-067 | Color blending | Colors are tinted, filtered, and blended as stored, in sRGB, without converting to linear light | Confirmed | M0 |
| DEC-068 | Top-down characters | A character controller setting turns off ground detection, slope handling, and one-way platforms | Confirmed | M2 |
| DEC-069 | Target platforms | Windows and Linux. macOS support is removed, including Metal shaders, signing, and notarization | Confirmed | M0 |
| DEC-070 | Flipped and rotated tiles | Stored as a mark on each cell, in the text format that DEC-061 introduces | Confirmed | M3 |
| DEC-071 | Several tilesets in one layer | A tileset can combine other tilesets, and a tilemap keeps exactly one | Confirmed | M3 |
| DEC-072 | Pathfinding for larger units | Square units of any whole number of tiles | Confirmed | M3 |
| DEC-073 | Paths when tiles change | The grid updates, existing paths do not, and scripts are notified | Confirmed | M3 |
| DEC-074 | Vertical sorting | Switched on for each layer in the project file | Confirmed | M3 |
| DEC-075 | Particles | Calculated on the processor, with settings on the component | Confirmed | M3 |
| DEC-076 | Custom shaders | Pixel shaders in HLSL, used through material files | Confirmed | M3 |
| DEC-077 | Shadows and normal maps | Not part of 2D lighting in M3 | Confirmed | M3 |
| DEC-078 | Tiled file types | Only the JSON format, `.tmj` and `.tsj` | Confirmed | M3 |
| DEC-079 | Result of a Tiled import | A prefab and tilesets, which importing again updates | Confirmed | M3 |
| DEC-080 | Language tables | One file per language, with values to insert and without rules for plurals | Confirmed | M3 |
| DEC-081 | M3 sample game | Night Watch, a small role-playing game about a sheepdog at night | Confirmed | M3 |
| DEC-082 | Drop to ground | The bottom of an object's character controller or colliders, or else of its picture, lands on solid tiles, solid colliders, and one-way platforms of layers it collides with | Confirmed | M3 |
| DEC-083 | Window and cursor while playing in the editor | The cursor is hidden only over the Game view and returns when the game stops. Fullscreen is refused with a message | Confirmed | M3 |
| DEC-084 | Where assistants connect | A separate program for one project. No connection to an open editor in M4 | Confirmed | M4 |
| DEC-085 | Protocol for assistants | The Model Context Protocol, versions 2026-07-28 and 2025-11-25, over standard input and output only. No new library | Confirmed | M4 |
| DEC-086 | Edits by assistants | Each edit is saved at once, as one step. It is refused if another program changed the file since it was read | Confirmed | M4 |
| DEC-087 | What assistants may change | The project folder only. Deleting uses the trash of DEC-044 | Confirmed | M4 |
| DEC-088 | Games run by assistants | No window and no sound. Time is supplied, so results do not depend on the speed of the machine. Saves go to `.mutt-cache/assistant` | Confirmed | M4 |
| DEC-089 | Vertical sync and frame rate limit | Both can be on, and the lower rate wins. There is no limit by default. If the system cannot turn vertical sync off, it stays on and scripts can tell. In the editor, changing them only writes a message | Confirmed | M4 |
| DEC-090 | Wiki | The tutorial, the manual, and the references are one website for people who make games. Zensical builds it from Markdown in `docs/wiki`, and GitHub Pages hosts it. The specifications and this document stay outside of it | Confirmed | M4 |
| DEC-091 | Versions | Semantic Versioning, beginning with 0.1.0. Before 1.0.0, a minor version may break games | Confirmed | M4 |
| DEC-092 | Releases | A workflow builds and publishes them, started by hand or by a tag. There is one download for making games, and a larger one for games with C++ code. There is no installer, and the programs are not signed | Confirmed | M4 |
| DEC-093 | Several players | Up to 8 on a shared screen, without split screen. The game assigns devices, and until then all of them count together as before. Everyone can use menus unless a game limits them to one player. The next gamepad goes to a player who has lost theirs | Confirmed | M4 |

---

# 26. Requirements Traceability and Change Management

## 26.1 Requirement Identification

Every requirement shall have a unique, permanent identifier.

Identifiers shall not be reused when requirements are removed or retired.

## 26.2 Traceability

Requirements should eventually be mapped to:

- Architecture components.
- Implementation modules.
- Development tasks.
- Test cases.
- Verification results.

## 26.3 Change Management

Changes to requirements should preserve the document's historical traceability.

When requirements are modified:

- Their existing IDs should be retained when the underlying requirement remains the same.
- New requirements should receive new IDs.
- Removed requirements should be marked as retired rather than deleted without a record.
- Dependencies and related test cases should be reviewed.

## 26.4 Future Documentation

The following documents accompany this SRS. The [specifications](specs/README.md) contain all of them:

1. Software Architecture Document (SAD).
2. Technology Stack and Dependency Specification.
3. Editor Workflow Specification.
4. Lua Scripting API Specification.
5. Implementation Roadmap.
6. Requirements Traceability Matrix.

---

# 27. Current Project Baseline

The following decisions have been explicitly confirmed:

| Area | Decision |
|---|---|
| Engine type | General-purpose 2D |
| Programming language | C++ |
| Platform layer | SDL3 |
| Physics library | Box2D 3.2.0 |
| Scripting language | Lua 5.4 |
| Object architecture | Composition-based OOP |
| Object model | GameObject + Components |
| Scene organization | Hierarchical scene tree |
| Component communication | Direct references + stable handles + typed events |
| Development workflow | Visual editor + scripting |
| Target platforms | Windows, Linux |
| Asset approach | External assets |
| Multithreading approach | Selective |
| Rendering backend | SDL_GPU |
| Audio library | SDL_mixer, playing WAV and Ogg Vorbis |
| Image decoding | SDL's built-in PNG loader |
| Text rendering | SDL_ttf, from M2 |
| Shader compiler | SDL_shadercross |
| Editor UI framework | Dear ImGui with docking |
| Reflection | Explicit C++ property registration |
| Scene and prefab format | JSON, designed for overrides and nesting |
| Play mode | Runs on a discarded copy of the scene. Game code never runs while editing |
| Script hot reload | Restarts the script, keeping Inspector-exposed properties |
| Game export | Current platform only at first |
| Component lifecycle | Callback contract in OBJ-019 |
| Frame order | Sequence in RUN-004 |
| Coordinates | World units with Y pointing up, and a project-level pixels-per-unit setting. One unit is one metre, and angles are in degrees |
| C++ standard | C++20 |
| Test framework | Catch2 |
| JSON library | nlohmann/json |
| C++ error handling | Result values; no exceptions across module boundaries |
| C++ game modules | Linked at build time |
| Supported systems | Windows 10 22H2 and Linux with glibc 2.39, or later |
| Save files | Readable JSON with a backup |
| Delivery | Milestones M0 to M4 |

**Important:** The confirmed decisions above establish the project's direction. They do not mean every associated feature has already been fully specified or implemented.

All requirements are confirmed, and so are their decisions. Changes to them follow Section 26.3. New requirements should be reviewed and confirmed before the milestone they belong to starts.

---

# 28. Revision History

## Version 1.19

- Added INP-010 (several players) to M4, and DEC-093, both confirmed.

## Version 1.18

- Confirmed DEC-090 (wiki) and DEC-092 (releases).

## Version 1.17

- Added DEC-090 (wiki), which is proposed, and retired DEC-064, which it replaces.
- Added BLD-008 (downloads), BLD-009 (semantic versions), and DEC-091 to M4, all confirmed, and DEC-092 (releases), which is proposed.

## Version 1.16

- Added RUN-010 (vertical sync) and RUN-011 (frame rate limit) to M4, and DEC-089, all confirmed.

## Version 1.15

- Recorded the low-end test machine in DEC-015.

## Version 1.14

- Added milestone M4 with AST-001 to AST-010, and DEC-084 to DEC-088, all confirmed. They give AI assistants access to a project.
- Added Section 23 for them. The sections after it moved by one, and this history uses their new numbers.

## Version 1.13

- Added RUN-008 (fullscreen switching) and RUN-009 (cursor visibility) to M3, and DEC-083, all confirmed.
- Corrected the number of M3 requirements in the milestone table, which did not count EDT-027.

## Version 1.12

- Added EDT-027 (drop to ground) to M3, and DEC-082, both confirmed.

## Version 1.11

- Added DEC-074 to DEC-081, all confirmed. They settle the points the M3 specifications had left for review.

## Version 1.10

- Added PHY-022 (moving platforms) to M2.
- Chose the low-end test machine in DEC-015.

## Version 1.9

- Approved M3. Confirmed its remaining 12 requirements, along with DEC-002.
- Added DEC-070 to DEC-073, all confirmed. They cover Tiled import and pathfinding.
- Retired REN-009, REN-018, REN-022, REN-025, and REN-026, which are not needed. No unscheduled requirements remain, so the "Later" row was removed from Section 1.6.

## Version 1.8

- Retired ANI-006 (skeletal animation), which is not needed.

## Version 1.7

- Removed macOS as a target platform (DEC-069), and added scope exclusion SCP-008.
- Retired SER-007 and BLD-007, along with DEC-022 and DEC-023, which only concerned macOS.
- Updated the M2 exit test, the platform coverage table in Section 1.7, SER-001, TEC-009, REN-027, REN-028, AUD-001, BLD-006, TST-003, DEC-059, and the baseline in Section 27 to match.

## Version 1.6

- Added DEC-067 and DEC-068, both confirmed. They come from checking the M3 requirements against the M0 specifications. DEC-067 applies to M0.

## Version 1.5

- Approved M2. Confirmed its remaining 56 requirements.
- Added DEC-049 to DEC-066, all confirmed. They settle the points the M2 specifications had left for review.
- Updated the baseline in Section 27 to match. DEC-023 (Mac hardware) stays open.

## Version 1.4

- Approved M1. Confirmed its remaining 34 requirements, along with DEC-008 and DEC-010.
- Added DEC-037 to DEC-048, all confirmed. They settle the points the M1 specifications had left for review. DEC-042 also applies to M0.
- Changed REN-035 to pack images when they are loaded instead of on import, following DEC-040.
- Updated the baseline in Section 27 to match.

## Version 1.3

- Recorded the reference machine's processor in DEC-015.

## Version 1.2

- Added DEC-025 to DEC-036, all confirmed. They settle the points the module specifications had left for review.
- Added SDL_ttf to ARC-004, following DEC-029.
- Updated the baseline in Section 27 to match.

## Version 1.1

- Added DEC-024 (world axis direction), confirmed as Y pointing up, and updated the coordinates entry in Section 27 to match.

## Version 1.0

- Approved as the M0 baseline. Confirmed the remaining 100 M0 requirements, along with DEC-012, DEC-013, DEC-015, DEC-017, and DEC-021.
- Confirmed JSON for project configuration and save data in DAT-010.

## Version 0.7

- Moved macOS verification to M2 (DEC-022). Added SER-007, the platform coverage table in Section 1.7, and DEC-023 (Mac hardware).
- Updated the M0 and M2 exit tests and the verification of SER-001, TEC-005, EDT-001, SCR-001, SCR-013, REN-001, REN-027, REN-028, INP-001, BLD-006, and TST-003 to match.

## Version 0.6

- Recorded Windows as the development platform in DEC-015.
- Added DEC-022 (macOS testing) and REN-035 (automatic texture packing).

## Version 0.5

- Recorded the reference machine in DEC-015, raised the targets for it in NFR-003 and NFR-004, and added a low-end test machine.
- Added DEC-021 (JSON library).

## Version 0.4

- Confirmed DEC-007 (component lifecycle), DEC-009 (frame order), and DEC-011 (coordinates), along with OBJ-019 and RUN-004.

## Version 0.3

- Confirmed DEC-016 (SDL_mixer), DEC-018 (Lua 5.4), DEC-019 (script state on hot reload), and DEC-020 (export for the current platform only).
- Updated TEC-009, SCR-013, SCR-015, and EDT-025 to match, and added SDL_mixer to ARC-004.

## Version 0.2

- Added milestones and a verification statement to every active requirement.
- Confirmed DEC-001, DEC-003, DEC-004, DEC-005, DEC-006, and DEC-014. Added proposed resolutions for the other v0.1 decisions, and added DEC-016 to DEC-020.
- Added 34 requirements: TEC-008, TEC-009, TEC-010, SCN-019, EDT-019, EDT-020, EDT-021, EDT-022, EDT-023, EDT-024, EDT-025, EDT-026, SCR-012, SCR-013, SCR-014, SCR-015, REN-030, REN-032, REN-033, REN-031, REN-034, REN-028, REN-029, PHY-018, PHY-019, PHY-020, PHY-021, UI-009, UI-010, RES-012, RES-013, BLD-007, NAV-001, NAV-002.
- Added scope exclusion SCP-007.
- Retired REN-011 (merged into REN-005), REN-010 (merged into ANI-002), DBG-007 (merged into SCR-009), DBG-003 (merged into PHY-017), OBJ-018 (merged into OBJ-009), PHY-001 (merged into TEC-003), TEC-007 (merged into ARC-004).
- Revised the text of ARC-004, ARC-005, DAT-010, EDT-014, EDT-015, NFR-003, NFR-004, NFR-006, NFR-007, OBJ-009, OBJ-012, OBJ-017, OBJ-019, PHY-015, PHY-017, REN-005, REN-023, REN-024, REN-025, REN-026, REN-027, RUN-004, SCN-008, SCN-016, SCN-017, SCN-018, SCR-009, TEC-003, TEC-005, TEC-006, TST-006.
- Aligned "shall" and "should" with each requirement's priority.
- Inserted Section 18 (Navigation), which moves later sections down by one.

## Version 0.1

- Initial draft.
