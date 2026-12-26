# Lua API

This lists what a script can use in M0. Section 6 lists what M1 adds, and section 7 what M2 adds. What M3 and M4 add is in the specs of the modules, and the [Lua reference](../wiki/reference/lua.md) has everything. [Husky](husky.md) explains how scripts run, handle errors, and are sandboxed. Later milestones add to this API and should not break it.

The reference is generated from the engine's registry, and a test fails if it is not up to date. No test reads this file, so the reference is right if the two disagree.

## 1. Script files

A script returns a table. Its functions are shared by every instance, and each instance has its own fields.

```lua
local Door = {}

Door.executionOrder = 10        -- optional, default 0; lower runs first

function Door:OnCreate()
    World.subscribe(self, "SwitchPressed", self.onSwitch)
end

function Door:onSwitch(event)
    self.gameObject:destroy()
end

return Door
```

| Callback | Argument |
|---|---|
| `OnCreate`, `OnEnable`, `OnStart`, `OnDisable`, `OnDestroy` | None |
| `OnUpdate(dt)` | Seconds since the last frame, after time scaling |
| `OnFixedUpdate(dt)` | Length of a fixed step in seconds |

[corgi.md §3](corgi.md#3-lifecycle) says when each one runs. `executionOrder` must be an integer and is read when the file loads.

### 1.1 Script instances

| Member | Meaning |
|---|---|
| `self.gameObject`, `self.transform` | The owner and its transform. Read-only |
| `self.enabled` | Turns this script on or off |
| `self:getComponent(type)` | Same as on the GameObject |
| `self:getComponents(type)` | Same as on the GameObject |
| `self:getScript(path)` | Same as on the GameObject |
| `self:subscribe(event, handler)` | Listens to the owner's events. See §4 |
| `self:destroy()` | Removes this script from its object |

These names, and the callback names, cannot be used for a script's own fields. Assigning to one is an error, apart from `enabled`. `executionOrder`, `properties`, and `requires` are also reserved, because the engine reads them from the script's table. So are `start`, `after`, and `every`, which M2 uses.

## 2. Values

| Type | Create | Fields and methods |
|---|---|---|
| `Vec2` | `Vec2(x, y)`, `Vec2.zero` | `x`, `y`, `:length()`, `:normalized()`, `:dot(v)`, `:distance(v)`, `:angle()`, `:rotated(degrees)` |
| `Rect` | `Rect(x, y, width, height)` | `x`, `y`, `width`, `height`, `:contains(point)` |
| `Color` | `Color(r, g, b, a)` from 0 to 1, or `Color("#RRGGBBAA")` | `r`, `g`, `b`, `a` |

- `Vec2` supports `+`, `-`, `*` and `/` by a number, negation, and `==`. The zero vector normalizes to zero.
- Values cannot be modified in place. Create a new one instead.
- Alpha is optional and defaults to 1.

How other types appear in Lua:

| Engine type | In Lua |
|---|---|
| Enum | Its name as a string: `body.bodyType = "kinematic"` |
| Array | A table, copied in both directions |
| Struct, such as query options | A plain table |
| Asset | Assign a `res://` path, which loads it if needed. Reading gives the path |
| Empty reference | `nil` |

Assigning a value of the wrong type is an error. A number outside the allowed range is clamped, with a warning.

## 3. Objects

### 3.1 GameObject

| Member | Meaning |
|---|---|
| `name` | Name |
| `active` | The object's own setting |
| `activeInHierarchy` | Whether it is really active, counting its ancestors. Read-only |
| `runWhilePaused` | Keeps updating during a game pause |
| `transform`, `parent` | Read-only. `parent` is `nil` at the top level |
| `:getChildren()` | Table of direct children, in order |
| `:setParent(parent, options)` | Moves the object into another one, or to the top level with `nil` |
| `:findChild(name)` | First match among all descendants, or `nil` |
| `:getComponent(type)` | First match, or `nil` |
| `:getComponents(type)` | Table of all matches |
| `:hasComponent(type)` | `true` or `false` |
| `:addComponent(type, properties)` | Adds a component. The properties table is optional |
| `:getScript(path)` | Instance of that script on this object, or `nil` |
| `:addScript(path)` | Adds a script and returns its instance |
| `:emit(event, data)` | Sends an event to this object. See §4 |
| `:subscribe(owner, event, handler)` | Listens to this object's events. See §4 |
| `:destroy()` | Destroys the object and its children in step 6 of the frame |
| `:isValid()` | `false` once the object is gone |

`:setParent(parent, options)` keeps the object where it is in the world. The options are optional: `keepLocal = true` keeps the local transform instead, which moves the object, and `index` is the position among the new siblings, starting at 1. See [corgi.md §7.2](corgi.md#72-m1-reparenting).

### 3.2 Components

Every component has `gameObject` (read-only), `enabled`, `:destroy()`, and `:isValid()`.

| Component | Properties | Methods |
|---|---|---|
| `Transform` | `position`, `rotation`, `scale`; read-only `worldPosition`, `worldRotation`, `worldScale` | `:teleport(worldPosition)`, `:toWorld(point)`, `:toLocal(point)` |
| `SpriteRenderer` | [dalmatian.md §2](dalmatian.md#2-textures-and-sprites) | None |
| `Camera` | [dalmatian.md §4](dalmatian.md#4-cameras) | None |
| `Rigidbody` | [boxer.md §2](boxer.md#2-bodies-and-colliders) | `:applyForce(force, point)`, `:applyImpulse(impulse, point)`, `:applyTorque(torque)`, `:applyAngularImpulse(impulse)`. `point` is optional |
| `BoxCollider`, `CircleCollider`, `CapsuleCollider`, `PolygonCollider` | [boxer.md §2](boxer.md#2-bodies-and-colliders) | None |
| `CharacterController` | [boxer.md §5](boxer.md#5-character-controller) | `:move(velocity, dt)`, which returns `velocity`, `grounded`, `hitWall`, `hitCeiling`, and `groundNormal` in a table |
| `Tilemap` | [dachshund.md §2](dachshund.md#2-tilemaps), except `cells` | `:getTile(x, y)`, `:setTile(x, y, tile)`, `:worldToCell(position)`, which returns two numbers |
| `Animator` | [poodle.md §2](poodle.md#2-playing-clips) | `:play(clip)`, `:restart()`, `:stop()`, `:isPlaying()` |

`Transform` cannot be disabled or destroyed.

## 4. Events

| Call | Listens to or sends on |
|---|---|
| `self:subscribe(event, handler)` | The script's own object |
| `object:subscribe(self, event, handler)` | Another object |
| `World.subscribe(self, event, handler)` | The world channel |
| `object:emit(event, data)` | One object |
| `World.emit(event, data)` | The world channel |

- The handler is called as `handler(self, event)`, so `self.onTouched` works directly.
- `subscribe` returns a subscription. `subscription:cancel()` ends it early. Otherwise it ends with the subscribing script.
- An event sent to one object is not repeated on the world channel. Physics events are the exception, because the engine sends them to both.
- Scripts declare their own events once, usually in a shared file: `World.defineEvent("SwitchPressed", {"switch", "count"})`. Defining the same event again with the same fields does nothing, and different fields are an error.
- Sending an undefined event or an unknown field is an error. A field left out is `nil`.

| Engine event | Fields |
|---|---|
| `CollisionBegin` | `self`, `other`, `selfCollider`, `otherCollider`, `point`, `normal` |
| `CollisionEnd` | `self`, `other`, `selfCollider`, `otherCollider` |
| `TriggerBegin`, `TriggerEnd` | `self`, `other`, `selfCollider`, `otherCollider` |

`self` and `other` are GameObjects. In an end event, `other` may already be destroyed, so check `event.other:isValid()`.

## 5. Services

**Scene**

| Function | Meaning |
|---|---|
| `Scene.find(name)` | First object with that name in tree order, or `nil` |
| `Scene.findAll(name)` | Table of all matches |
| `Scene.createObject(name, parent)` | Creates an object. `parent` is optional |
| `Scene.load(path)` | Changes scene in step 6 of the frame |
| `Scene.reload()` | Loads the current scene again |
| `Scene.path()` | Path of the current scene |

**Physics**

| Function | Meaning |
|---|---|
| `Physics.raycast(from, to, options)` | Nearest hit, or `nil` |
| `Physics.raycastAll(from, to, options)` | Table of hits, nearest first |
| `Physics.overlapBox(center, size, options)` | Table of colliders |
| `Physics.overlapCircle(center, radius, options)` | Table of colliders |
| `Physics.overlapPoint(point, options)` | Table of colliders |
| `Physics.castBox(from, to, size, options)` | Nearest hit, or `nil` |
| `Physics.castCircle(from, to, radius, options)` | Nearest hit, or `nil` |
| `Physics.gravity` | A `Vec2` that can be changed |

`options` is always optional: `{ layers = {"enemy"}, includeTriggers = true, ignore = self.gameObject }`. [boxer.md §4](boxer.md#4-events-and-queries) describes the options and hits.

**Input**: `isDown`, `wasPressed`, `wasReleased`, `axis`, `vector`, `mousePosition`, `mouseDelta`, and `mouseWheel`, described in [vizsla.md §3](vizsla.md#3-reading-actions).

**Screen**: `camera`, `size`, `toWorld`, and `fromWorld`, described in [dalmatian.md §4](dalmatian.md#4-cameras).

**Time**

| Member | Meaning |
|---|---|
| `Time.delta` | Seconds since the last frame, after time scaling |
| `Time.unscaledDelta` | The same without scaling or pausing |
| `Time.fixedDelta` | Length of a fixed step |
| `Time.elapsed` | Game time since the first scene started |
| `Time.timeScale` | Speed of game time. Can be changed, from 0 upwards |
| `Time.paused` | Whether the game is paused. Read-only |
| `Time.setPaused(paused)` | Pauses or resumes from the next frame |

**Others**

| Function | Meaning |
|---|---|
| `World.emit`, `World.subscribe`, `World.defineEvent` | See §4 |
| `Log.debug(text)`, `Log.info(text)`, `Log.warn(text)`, `Log.error(text)` | Writes to the log with the script's file and line |
| `Game.quit()` | Ends the game after the current frame. In the editor, it stops play mode |

`print` does the same as `Log.info`. [husky.md §4](husky.md#4-sandbox) lists the standard Lua libraries that are available.

## 6. Added in M1

| Addition | Specified in |
|---|---|
| `Script.properties`, `Property.object()`, `Property.component(type)`, `Property.asset(type)`, `Property.array(item)` | [husky.md §6.1](husky.md#61-m1-script-properties) |
| `Script.requires` | [corgi.md §7.1](corgi.md#71-m1-component-requirements) |
| `object:setParent(parent, options)` | [corgi.md §7.2](corgi.md#72-m1-reparenting) |
| `friction` and `restitution` on colliders and `Tilemap` | [boxer.md §7.1](boxer.md#71-m1-materials) |

`Script` stands for the table a script file returns.

## 7. Added in M2

| Addition | Specified in |
|---|---|
| `self:start(fn)`, `self:after(seconds, fn)`, `self:every(seconds, fn)`, and the `Wait` functions | [husky.md §6.4](husky.md#64-m2-coroutines-and-timers) |
| `Scene.instantiate(path, options)` | [corgi.md §7.3](corgi.md#73-m2-prefabs) |
| `object.persistent` | [corgi.md §7.4](corgi.md#74-m2-persistent-objects) |
| `Scene.loadAsync(path, options)` | [corgi.md §7.5](corgi.md#75-m2-loading-scenes-in-the-background) |
| `Assets.loadAsync(paths)` | [labrador.md §4.2](labrador.md#42-m2-background-loading) |
| `Save` service | [labrador.md §4.4](labrador.md#44-m2-save-data) |
| `Audio` service and `AudioSource` | [basset.md §2](basset.md#2-playing-sounds) |
| `UI` service, `Canvas`, `UIRect`, `UIStack`, `UIImage`, `UIText`, `UIButton` | [papillon.md](papillon.md) |
| `TextRenderer` | [dalmatian.md §7.3](dalmatian.md#73-m2-text) |
| `Camera`: `zoom`, `bounds`, `smoothTime`, `deadZone`, `:snap()`. `Screen.area()` | [dalmatian.md §7.4](dalmatian.md#74-m2-camera-controls) |
| `Input`: contexts, rebinding, `lastDevice` | [vizsla.md §4](vizsla.md#4-later-milestones) |
| `Animator`: `states`, `state`, `:set(name, value)`, `:trigger(name)` | [poodle.md §3.1](poodle.md#31-m2-states) |
| `CharacterController`: `snapDistance`, `hasGround`, `:dropThrough()`, and `groundVelocity` in the result of `:move`. `oneWay` on box and polygon colliders | [boxer.md §7](boxer.md#7-later-milestones) |
| `Tilemap`: `:getTileProperty(x, y, name)`, `:findTiles(name, value)` | [dachshund.md §5.3](dachshund.md#53-m2-tile-properties) |

| Engine event | Sent to | Fields |
|---|---|---|
| `Clicked`, `Hovered`, `Focused` | The UI element's object | `button` |
| `Cancelled` | The canvas's object | `canvas` |
| `SoundFinished` | The source's object | `source`, `clip` |
| `AnimationEvent` | The animator's object | `name`, `clip` |
| `AnimationFinished` | The animator's object | `clip` |
| `FocusChanged` | The world channel | `focused` |
| `GamepadConnected`, `GamepadDisconnected` | The world channel | `name`, `device`, `player` |
