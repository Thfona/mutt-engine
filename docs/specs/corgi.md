# Corgi: Objects and Scenes

| | |
|---|---|
| Target | `mutt_corgi` |
| First needed | M0 |
| Depends on | Basenji, Beagle, Collie, Labrador |

Corgi herds the GameObjects. It owns objects, components, the scene tree, transforms, the lifecycle, events, and scene files.

## 1. Object model

```text
World
├── Scene (one in M0, several from M3)
│   └── GameObject ── children
│       ├── Transform (always present)
│       └── Component, Component, ...
└── Systems (physics, rendering, ...)
```

- `GameObject` is final. Behaviour comes from components.
- The scene owns its objects, and each object owns its components and children. Everything else refers to them by handle.
- An object may hold several components of the same type.
- `Transform` is built in and cannot be removed or duplicated.
- A `World` holds a list of scenes, even though M0 never has more than one. Code that needs an object's scene asks the object, and file IDs are looked up within one loaded scene, never across the world. Several loaded scenes (M3) can then be added without changing other modules.

```cpp
GameObject* player = scene.createObject("Player", parent);
Rigidbody*  body   = player->addComponent<Rigidbody>();
Collider*   box    = player->getComponent<BoxCollider>();   // nullptr if absent
bool        has    = player->hasComponent<Rigidbody>();
Handle<GameObject> h = player->handle();
```

`getComponent` returns the first match in the order components were added, and also matches base types: asking for `Collider` finds a `BoxCollider`. `getComponents` returns all matches.

### 1.1 Identity

| Identifier | Scope | Use |
|---|---|---|
| Handle | Unique while the program runs | All references in memory |
| File ID (64 random bits) | Unique within one scene or prefab file | References in files |

They are separate because one file can be loaded more than once, for example by two prefab instances.

### 1.2 Active state

An object runs only if it and all its ancestors are active. A component runs only if its object does and the component is enabled. Inactive objects receive no updates and are not drawn or simulated.

An object also has a `runWhilePaused` setting, off by default. It applies to the object and all its descendants, and is explained in [greyhound.md §3](greyhound.md#3-pausing).

## 2. Hierarchy and transforms

`setParent` refuses an object's own descendant and returns an error. It also refuses an object that is being destroyed, because that one would never be removed. Destroying an object destroys its children. Children keep their order, which is saved.

Objects can be inside each other up to 1,000 levels deep. Going further is an error, because the engine walks through children by recursion.

`Transform` stores local position, rotation, and scale. The world transform is the parent's world matrix times the local matrix. It is calculated when first read after a change, so gameplay code always sees current values. Step 7 of the frame resolves the rest. Setters refuse values that are infinite or undefined, log an error, and keep the old value.

A rotated child under a parent with unequal X and Y scale can become skewed. The world matrix is still correct and draws correctly, but `worldRotation` and `worldScale` are approximations in that case.

A mirrored matrix can be described by a negative X or a negative Y scale. When an object keeps its place under a new parent, a negative X scale stays one, so a character that faces left does not turn upside down.

`worldRotation` is the direction of the object's X axis in the world, and a mirrored object has a negative Y in `worldScale`. An object with the scale `(-1, 1)` below a parent therefore has a `worldRotation` of 180° or −180° and a `worldScale` of `(1, -1)`, which is the same picture. An object without a parent returns its own `rotation` and `scale` unchanged.

`World::structureRevision` changes with every change of the hierarchy, and `GameObject::treeRevision` only with those in the same tree. Systems use them to skip work.

### 2.1 Poses for rendering

Objects moved in fixed steps need smoothing between steps. For those objects, `Transform` keeps the poses from the last two fixed steps. `renderMatrix(alpha)` blends them, and gameplay code never sees the blended value.

- Boxer marks bodies and characters as fixed-step movers.
- Children of a fixed-step mover follow its blended pose.
- `teleport` moves an object without blending, so it does not streak across the screen.

## 3. Lifecycle

The callbacks are those in OBJ-019. Corgi alone calls them.

| Situation | Behaviour |
|---|---|
| Object created during play | The handle is valid immediately, and components can be added and configured. OnCreate and OnEnable run in step 6 of the same frame, and OnStart in step 2 of the next (DEC-030). The object is drawn once in between, so what can be seen belongs in OnCreate |
| Component added to an existing object | Same as above |
| Scene loaded | All objects are built and references resolved, then OnCreate runs for all, then OnEnable for all |
| Object activated or deactivated | OnEnable or OnDisable runs immediately |
| Component not yet started | Receives no OnFixedUpdate or OnUpdate |
| `destroy()` called | The object stays valid but receives no more updates. Step 6 runs OnDisable, then OnDestroy, then removes it |
| Parent destroyed | Children are destroyed first |
| Created and destroyed before step 6 | Removed with no callbacks, since OnCreate never ran |

**Order.** Within a phase, components run by execution order, then by creation order. Execution order is an integer, 0 by default, and lower runs first. C++ components set it when registering the type. Scripts set it with `executionOrder` in the script file, as shown in [lua-api.md §1](lua-api.md#1-script-files).

**Structural changes.** Creation and destruction are queued and applied in step 6. Changes made by callbacks during step 6 are applied in the same step, for up to 32 rounds. Anything left waits for the next frame and is logged as an error, which stops endless spawning from freezing the game.

### 3.1 M2: Lifetime

`Component::lifetime()` returns a `weak_ptr` that expires after OnDestroy, and when a script starts again with a new version of its file. A service that does something for a component, such as keeping its input context, holds this instead of asking to be told about the end.

## 4. Events

An event is a registered struct. There is one channel per world and one per GameObject.

```cpp
struct DoorOpened { Handle<GameObject> door; };

world.events().subscribe<DoorOpened>(*this, &Hud::onDoorOpened);
world.events().emit(DoorOpened{door});          // the world channel
doorObject->events().emit(DoorOpened{door});    // that object's channel
```

- Emitting outside a dispatch delivers immediately, before `emit` returns.
- Emitting during a dispatch adds the event to a queue, delivered in emission order after the current event.
- Each queued event is one level deeper than the event that caused it. Beyond the limit, 32 by default, it is dropped and logged as an error.
- A subscription belongs to a component and ends with it. If the component is destroyed during dispatch, it receives nothing further. Disabled components receive no events.
- Subscribers added during a dispatch first receive the next event.

## 5. Scenes

`World::requestScene(path)` changes scene in step 6:

1. Load the new scene file and its assets.
2. If that fails, log the error and keep the current scene.
3. Build the objects of the new scene. If that fails, keep the current scene as well.
4. Destroy the old scene's objects, then run OnCreate and OnEnable for the new ones.
5. Unload assets that nothing uses.

If several changes are requested in a frame, the last one wins and a warning is logged. In M0 the load blocks the frame.

## 6. Scene and prefab files

Both use the same structure. Overrides and nesting are part of version 1, although the features arrive in M2 and M3.

```json
{
  "format": "mutt.scene",
  "version": 2,
  "objects": [
    {
      "id": "9f2c41d07ab3e815",
      "name": "Player",
      "transform": { "position": [2, 1] },
      "components": [
        { "id": "03bd6612f08a7c94", "type": "SpriteRenderer",
          "properties": { "sprite": { "$asset": "7d3f0a9be1c24c7f8a51d2067be94f13", "path": "res://hero.png" } } }
      ]
    },
    {
      "id": "b81e5529c3f04d6a",
      "parent": "9f2c41d07ab3e815",
      "prefab": {
        "asset": { "$asset": "e2a9c05d7714463c9b3f8810ad5e62b7", "path": "res://sword.prefab" },
        "overrides": [
          { "target": ["44d1f7a2960be35c"], "component": "5ac07e13b2d98f46", "property": "tint", "value": "#FF0000FF" }
        ],
        "added": [],
        "removed": []
      }
    }
  ]
}
```

| Field | Meaning |
|---|---|
| `id` | File ID. Required |
| `name`, `active`, `parent` | Optional. Defaults are `"GameObject"`, `true`, and none |
| `runWhilePaused` | Optional, default `false` |
| `persistent` | Optional, default `false`. From M2, for objects at the top level. See §7.4 |
| `components[].enabled` | Optional, default `true` |
| `prefab` | Marks a prefab instance and replaces `components` |
| `overrides[].target` | Path of file IDs from the instance to the object. More than one entry reaches into a nested prefab |
| `overrides[].component` | File ID of the component. Omitted for the object's own fields: transform, `name`, `active`, or `runWhilePaused` |
| `added`, `removed` | Objects and components added to or removed from the instance. Must be empty before M2. Described in [§7.3](#73-m2-prefabs) |

- Objects are listed in tree order, parents before children, so saved files are stable. When loading, any order is accepted.
- A `.prefab` file has the format `mutt.prefab` and exactly one root object.
- A component whose type is not registered does nothing, and is written back unchanged when the scene is saved. Unknown properties are kept in the same way. Both produce a warning.
- A `Transform` has no file ID, so a reference to one names only its object.

## 7. Later milestones

### 7.1 M1: Component requirements

A type declares what it needs on the same object:

```cpp
r.component<Animator>("Animator").requires_<SpriteRenderer>();
```

A script uses `Player.requires = { "Rigidbody" }`. The names must be of types that can be added themselves.

- Adding a component first adds the missing requirements with default values, including theirs in turn. In the editor this is one undo step.
- A base type is satisfied by any type derived from it. If it is missing and the base cannot be created itself, the declaration must name a type to add: `requires_<Collider, BoxCollider>()`.
- Removing a component that another one needs returns an error that names both. Destroying the whole object is always allowed.
- A circle of requirements is an error at startup.
- A scene file with a missing requirement still loads. The component is added, with a warning.
- In edit mode, a script's requirements are read from its file along with its [properties](collie.md#52-m1-types-from-scripts). Choosing a script therefore adds what it needs, in the same undo step.

`Animator` is the only built-in component with a requirement in M1.

### 7.2 M1: Reparenting

```cpp
Result<void> setParent(GameObject* parent, Keep keep = Keep::World, int index = -1);
```

Lua uses `object:setParent(parent, options)`, where `options` can be `{ keepLocal = true, index = 1 }`. Lua counts positions from 1 and C++ from 0. Leaving out the index, or passing -1 in C++, means last.

- The change is immediate. If it makes the object active or inactive, OnEnable or OnDisable runs at once.
- Keeping the world transform calculates a new local transform. If the new parent has unequal X and Y scale and the object is rotated, an exact result may not exist. The closest one is used, and a warning is logged.
- Keeping the local transform moves the object in the world. A physics body is then teleported.
- Moving an object to another scene is part of M3.

### 7.3 M2: Prefabs

A prefab is a file with one root object and its descendants. A scene can contain linked **instances** of it.

```lua
local arrow = Scene.instantiate("res://arrow.prefab", {
    position = self.transform.worldPosition, rotation = 90, parent = nil, name = "Arrow",
})
```

`Scene.instantiate` returns the root object immediately. As with any object created during play, OnCreate runs in step 6 (DEC-030), so properties can be set first. If the prefab is not loaded yet, the call loads it and may cause a slow frame. Scripts avoid this by holding the prefab in a [property](husky.md#61-m1-script-properties), which loads it with the scene.

**What an instance stores.** Only its differences from the prefab:

| Entry | Meaning |
|---|---|
| `overrides` | Changed properties. A list or struct is replaced as a whole |
| `added` | Components, and objects with their descendants, that the prefab does not have (DEC-055) |
| `removed` | Objects and components of the prefab that this instance does not have |

```json
"added": [
  { "target": [], "component": { "id": "71c0…", "type": "BoxCollider", "properties": {} } },
  { "target": ["44d1f7a2960be35c"], "object": { "id": "c3a8…", "name": "Hat", "components": [] } }
],
"removed": [ { "target": ["44d1f7a2960be35c"], "component": "5ac07e13b2d98f46" } ]
```

`target` works as it does in `overrides`, and an empty list means the root. In `added`, it names the object that receives the component or child. A nested `object` can have `children` in the same form.

- The root's name, position, and rotation always belong to the instance, so moving a prefab's root does not move its instances.
- An instance is built from the prefab and its differences each time a scene loads. A changed prefab therefore updates every instance, and overridden values stay.
- If a difference refers to something the prefab no longer has, it is ignored with a warning. It stays in the file until someone removes it.
- To refer to an object inside an instance, a file uses the path from the instance: `{"$object": ["b81e5529c3f04d6a", "44d1f7a2960be35c"]}`.
- References inside a prefab point to objects of the same instance. A prefab cannot refer to objects in a scene.
- During play, instances are ordinary objects with no link to the prefab.

**Details.**

- `position` and `rotation` in `Scene.instantiate` are in the parent, like the transform itself. Without a parent, they are in the world.
- An override of a component names one of its properties, `enabled`, or `properties.` followed by the name of a property that the script declares. An override of an object names `name`, `active`, `runWhilePaused`, `persistent`, `position`, `rotation`, or `scale`.
- An object that is placed inside an instance and is an instance itself has its own entry in the scene. Its `parent` is then the path to the object in the outer instance, in the same form as in a reference.
- In memory, every object and component of an instance has an ID of its own. It is calculated from the ID of the instance and the ID in the prefab, so it is the same each time the scene loads. Undo, copying, and script reloading rely on it.
- In edit mode, an instance remembers the version of the prefab that it was built from, and saving compares it with that version. A prefab that changes while the scene is open therefore does not turn into differences.
- If the prefab of an instance is missing or broken, the scene still loads. An empty object takes the place of the instance, with an error in the log, and its entry stays in the file as it was.

### 7.4 M2: Persistent objects

`persistent` is a setting on top-level objects, `false` by default. A persistent object and its descendants are kept when the scene changes. Its physics bodies, scripts, and subscriptions continue, and OnDestroy is not called.

- Returning to the scene that contains the object would create a second copy. The loader therefore skips a persistent object if the one it created before still exists (DEC-056). This is checked by file ID and scene.
- References from a persistent object to the old scene become invalid.
- Setting `persistent` on a child object is an error.
- A persistent object that is placed inside another one is no longer persistent, and a warning is logged. An instance inside another object ignores the setting of its prefab.
- In edit mode, persistent objects are replaced like all others.

### 7.5 M2: Loading scenes in the background

```lua
local loading = Scene.loadAsync("res://level2.scene", { activate = false })
-- loading.progress is 0 to 1, loading.ready is true or false, loading.error is text or nil
loading:activate()
```

- The scene file and its assets are read and decoded on workers, while the current scene keeps running.
- When everything is ready, the change happens in step 6. With `activate = false`, it waits for `activate()`.
- Creating the objects still happens in a single frame, because it runs game code.
- If loading fails, the current scene stays, and `error` gives the reason.
- Starting another load cancels the first, and so does `Scene.load`. Its `error` then says so.
- An image or another asset of the scene that does not load is no reason to stop. The scene appears with a placeholder, as it does with `Scene.load`.
- `activate` is `true` if it is left out.

`Scene.load` stays as it was: it waits for the load to finish. For a loading screen, load a small scene first and call `loadAsync` from there.

### 7.6 M3: Nested prefabs

A prefab can contain instances of other prefabs, in the same form as a scene does. No format changes, because version 1 reserved it.

- A path in `target` or in a reference gets one more ID for each level.
- The name, position, and rotation of an instance belong to whatever contains it: the scene, or the prefab around it.
- A difference can be applied to the prefab of any level that it is inside of. Unlinking an instance makes its objects ordinary on every level.
- If a prefab inside another one is missing, an empty object takes its place, and its entry in the file is kept.
- If a value is changed on several levels, the outermost change counts. An instance in a scene therefore overrides what the outer prefab says about the inner one.
- An instance can add an instance of a prefab to itself, like any other object.
- A prefab cannot contain itself, directly or through others. The editor refuses the change that would cause it, and a file that has such a circle is an error that names its members.
- At most 16 levels are allowed.
- A changed prefab updates every instance of it in the open scene, on every level.
- The root of a prefab cannot be an instance itself. Variants of prefabs are therefore not possible.

### 7.7 M3: Several loaded scenes

```lua
local house = Scene.load("res://house.scene", { add = true })   -- a LoadedScene
house:unload()
```

| Lua | Effect |
|---|---|
| `Scene.load(path, { add = true })` | Loads a scene and keeps the others. The result is a `LoadedScene`, which is valid at once. The objects appear in step 6 |
| `Scene.loadAsync(path, { add = true })` | The same in the background. `loading.scene` is the `LoadedScene`, also before the objects appear |
| `scene:unload()` | Destroys its objects in step 6 |
| `scene.path`, `scene:isLoaded()`, `scene:roots()` | `roots` leaves out persistent objects |
| `scene.error` | Why the scene did not appear, or `nil` |
| `Scene.loaded()` | All loaded scenes, in the order in which they were loaded |
| `object.scene` | The scene of an object, or `nil` for a persistent one |
| `object:moveToScene(scene)` | Only for top-level objects. Descendants go along. A persistent object is no longer persistent, because it belongs to that scene |

- Without `add`, `Scene.load` still replaces every scene, as before. It also cancels scenes that were requested earlier and have not appeared. Those requested after it are added to the new scene.
- The same holds for `Scene.loadAsync`. A scene that is added in the background after such a change waits for it, unless the change is not activated yet. The result therefore does not depend on which is ready first.
- A scene that is unloaded before its objects appear never appears.
- `Scene.find` and `Scene.findAll` search all scenes, in the order in which they were loaded. `Scene.path` and `Scene.reload` mean the main scene, and `reload` replaces all scenes.
- Scenes share physics, cameras, audio, and input. The camera with the highest `priority` is used, whichever scene it is in.
- The first scene is the main one. `Scene.instantiate` and `Scene.createObject` without a parent put objects there, or into another scene: `scene` in the options of `instantiate`, and the third argument of `createObject`. If the main scene is unloaded, the next one takes its place. The last scene cannot be unloaded.
- Placing an object below one of another scene moves it to that scene.
- The same scene can be loaded twice. Each has its own objects, and DEC-056 still prevents a second copy of a persistent one.
- References between scenes are possible while the game runs, and cannot be saved in files.
- Objects of different scenes update in the order in which the scenes were loaded.
- An asset is unloaded once no loaded scene uses it, at the end of a scene change.
- The editor still opens one scene at a time (DEC-037). While playing, the Hierarchy shows each loaded scene as a group.

## 8. Tests

- In M3: a change to an inner prefab appears in instances of the outer one, except where a level overrides it. A circle of prefabs is refused.
- In M3: two scenes run together, and their objects collide. Unloading one leaves the objects, assets, and subscriptions of the other as they were.
- In M2: a prefab with overrides, additions, and removals survives a round trip. Changing the prefab updates only values that are not overridden.
- In M2: two instances of one prefab keep their internal references separate.
- In M2: a persistent object keeps its state through a scene change, and returning to its scene does not duplicate it.
- In M2: an animation keeps playing smoothly while a large scene loads. A failed load leaves the current scene running.
- In M1: adding a component adds its requirements, and removing a required one is refused.
- In M1: world position, rotation, and scale are unchanged after reparenting under a uniformly scaled parent.
- A world in edit mode draws its objects and calls no lifecycle callbacks.
- Every OBJ-019 callback fires in the documented order and number, including for inactive objects.
- An object that destroys itself during its own update is gone by the next frame.
- Reparenting to a descendant fails. A parent with 1,000 children survives a round trip.
- World transforms match expected values through three levels with rotation and scale.
- Events: only subscribed types arrive, nested events keep emission order, recursion stops at the limit, and destroying a subscriber during dispatch is safe.
- A failed scene change keeps the current scene. Repeated changes do not increase memory use.
- References between objects, components, and assets survive a round trip.

## 9. Requirements owned

| Requirement | Where |
|---|---|
| ARC-002 | §1 |
| ARC-009 | §3 and [mutt.md §4](mutt.md#4-threading) |
| OBJ-001 | §1 |
| OBJ-002 | §1.1 |
| OBJ-003 | §1, §6 |
| OBJ-004 | §1.2 |
| OBJ-005 | §1 |
| OBJ-006 | §1 |
| OBJ-007 | §1 |
| OBJ-008 | §1 and [mutt.md §2](mutt.md#2-module-interface) |
| OBJ-009 | §3 |
| OBJ-010 | §1 |
| OBJ-012 | §7.1 |
| OBJ-013 | §1 |
| OBJ-014 | §1.1 |
| OBJ-015 | §4 |
| OBJ-016 | §4 |
| OBJ-017 | §4 |
| OBJ-019 | §3 |
| SCN-001 | §1 |
| SCN-002 | §2 |
| SCN-003 | §2 |
| SCN-004 | §2 |
| SCN-005 | §2 |
| SCN-006 | §2 |
| SCN-007 | §7.2 |
| SCN-008 | §7.2 |
| SCN-009 | §5 |
| SCN-010 | §5 |
| SCN-011 | §5 |
| SCN-012 | §7.4 |
| SCN-013 | §7.5 |
| SCN-014 | §7.3 |
| SCN-015 | §7.3 |
| SCN-016 | §6, §7.6 |
| SCN-017 | §6, §7.3 |
| SCN-018 | §7.3 |
| SCN-019 | §7.7 |
| DAT-001 | §6 |
| DAT-002 | §6 |
| DAT-004 | §6, §7.3 |
| DAT-005 | §6 and [collie.md §3](collie.md#3-references) |
| RUN-007 | §3 |
