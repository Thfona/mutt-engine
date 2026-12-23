# Lua reference

Everything that scripts can use in this version of the engine. [The Lua API](../specs/lua-api.md) explains how it fits together.

This file is generated. To update it, build the target `mutt_update_reference`.

## Global functions

| Member | Meaning |
|---|---|
| `Vec2(x, y)` | Creates a vector. |
| `Rect(x, y, width, height)` | Creates a rectangle. |
| `Color(r, g, b, a)` | Creates a colour from numbers between 0 and 1, or from text such as "#FF8000FF". |
| `print(...)` | The same as Log.info, for any number of values. |
| `require(name)` | Runs a script file once and returns its result. "scripts.player" is res://scripts/player.lua. |

## Values

### Vec2

| Member | Meaning |
|---|---|
| `Vec2.zero` | The vector (0, 0). |
| `vector.x` | The horizontal part. Read-only. |
| `vector.y` | The vertical part. Read-only. |
| `vector:length()` | The length. |
| `vector:normalized()` | The same direction with a length of 1. The zero vector stays zero. |
| `vector:dot(other)` | The dot product. |
| `vector:distance(other)` | The distance between two points. |
| `vector:angle()` | The direction in degrees, counterclockwise from the right. |
| `vector:rotated(degrees)` | The vector turned counterclockwise. |

### Rect

| Member | Meaning |
|---|---|
| `rect.x` | The left edge. Read-only. |
| `rect.y` | The bottom edge in the world. Read-only. |
| `rect.width` | The width. Read-only. |
| `rect.height` | The height. Read-only. |
| `rect:contains(point)` | Whether a point is inside. |

### Color

| Member | Meaning |
|---|---|
| `color.r` | Red. Read-only. |
| `color.g` | Green. Read-only. |
| `color.b` | Blue. Read-only. |
| `color.a` | Opacity. Read-only. |

## Scripts

Every script instance has these.

| Member | Meaning |
|---|---|
| `self.gameObject` | The object the script belongs to. Read-only. |
| `self.transform` | The transform of the object. Read-only. |
| `self.enabled` | Turns this script on or off. |
| `self:getComponent(type)` | The same as on the GameObject. |
| `self:getComponents(type)` | The same as on the GameObject. |
| `self:getScript(path)` | The same as on the GameObject. |
| `self:subscribe(event, handler)` | Calls handler(self, event) for events of the script's own object. Returns the subscription. |
| `self:destroy()` | Removes this script from its object in step 6 of the frame. |

### Subscription

Returned by every `subscribe`.

| Member | Meaning |
|---|---|
| `subscription:cancel()` | Ends the subscription early. |

### Properties

A script lists its properties in the table that it returns. The editor shows them, and scenes save them. They are fields of `self`, which have their values before `OnCreate`.

```lua
Player.properties = {
    { "speed", 6, min = 0, tooltip = "Units per second" },
    { "lives", 3, integer = true },
    { "mode", "walk", choices = { "walk", "fly" } },
    { "target", Property.object() },
}
```

The default sets the type. `Property` declares types without an obvious default. The options are `min`, `max`, `step`, `tooltip`, `label`, `integer` for numbers, and `choices` for text.

| Member | Meaning |
|---|---|
| `Property.object()` | Declares a script property that refers to a GameObject. |
| `Property.component(type)` | Declares a script property that refers to a component of a type. |
| `Property.asset(type)` | Declares a script property that names an asset, such as a "Texture". Its value is the path. |
| `Property.array(item)` | Declares a script property that is a list. The item is an example of what it holds, such as 0 or Vec2.zero. |

## Objects

### AssetLoad

Assets that are loaded in the background. They stay loaded while a script keeps this.

| Field | Type | Meaning |
|---|---|---|
| `progress` | number | From 0 to 1. Never goes backwards. Read-only |
| `ready` | boolean | Whether every asset has loaded or failed. Read-only |
| `errors` | list of string | What went wrong, once it is ready. Empty if all is well. Read-only |

| Function | Returns | Meaning |
|---|---|---|
| `object:cancel()` | nothing | Stops assets that have not finished loading. |

### GameObject

An object in a scene.

| Field | Type | Meaning |
|---|---|---|
| `name` | string |  |
| `active` | boolean | The object's own setting |
| `activeInHierarchy` | boolean | Whether the object is really active, counting its ancestors. Read-only |
| `runWhilePaused` | boolean | Keeps updating during a game pause, together with all descendants |
| `persistent` | boolean | Keeps the object and its descendants when the scene changes. Top level only |
| `transform` | Component | Read-only |
| `parent` | GameObject | Read-only |

| Function | Returns | Meaning |
|---|---|---|
| `object:getChildren()` | list of GameObject | Direct children, in order. |
| `object:findChild(name: string)` | GameObject | The first match among all descendants, or nil. |
| `object:setParent(parent: GameObject, options: ReparentOptions or nil)` | nothing | Moves the object into another one, or to the top level with nil. It stays where it is in the world. |
| `object:destroy()` | nothing | Destroys the object and its children in step 6 of the frame. |
| `object:getComponent(type)` | | The first component of a type or a type based on it, or nil. |
| `object:getComponents(type)` | | All components of a type or a type based on it. |
| `object:hasComponent(type)` | | Whether the object has a component of a type. |
| `object:addComponent(type, properties)` | | Adds a component. The table of properties is optional. |
| `object:getScript(path)` | | The instance of a script on this object, or nil. |
| `object:addScript(path)` | | Adds a script and returns its instance. |
| `object:emit(event, data)` | | Sends an event to this object. |
| `object:subscribe(self, event, handler)` | | Calls handler(self, event) for events of this object. Returns the subscription. |
| `object:isValid()` | | False once the object is gone. |

### SceneLoad

A scene that is loaded in the background.

| Field | Type | Meaning |
|---|---|---|
| `progress` | number | From 0 to 1. Never goes backwards. Read-only |
| `ready` | boolean | Whether the scene can appear without waiting. Read-only |
| `error` | string or nil | Why the scene will not appear. Read-only |

| Function | Returns | Meaning |
|---|---|---|
| `object:activate()` | nothing | Changes to the scene, once it is ready. |

## Components

### Every component

| Member | Meaning |
|---|---|
| `component.gameObject` | The object it belongs to. Read-only. |
| `component.enabled` | Turns the component on or off. |
| `component:destroy()` | Removes the component in step 6 of the frame. |
| `component:isValid()` | False once the component is gone. |

### Animator

Plays an animation clip with the SpriteRenderer of its object.

| Field | Type | Meaning |
|---|---|---|
| `clip` | AnimationClip path | The current clip |
| `playOnStart` | boolean | Starts by itself |
| `speed` | number | 1 is normal speed, and 0 freezes |
| `loop` | boolean or nil | The clip decides if empty |

| Function | Returns | Meaning |
|---|---|---|
| `component:play(clip: AnimationClip path)` | nothing | Starts a clip. Playing the current clip again does not restart it. |
| `component:restart()` | nothing | Plays the current clip from its first frame. |
| `component:stop()` | nothing | Stops on the current frame. |
| `component:isPlaying()` | boolean | False once a clip without looping has ended. |

### BoxCollider

A rectangle.

It is also a Collider, and has everything listed there.

| Field | Type | Meaning |
|---|---|---|
| `size` | Vec2 | Width and height |
| `oneWay` | boolean | Blocks only what lands on its top. A trigger never blocks |
| `offset` | Vec2 | Centre of the shape, relative to the object |
| `isTrigger` | boolean | Detects others without stopping them |

### Camera

Shows a part of the world.

| Field | Type | Meaning |
|---|---|---|
| `height` | number | World units visible vertically. From 0.001 to 1e+06 |
| `zoom` | number | 2 shows half the height. From 0.001 to 1000 |
| `background` | Color |  |
| `priority` | integer | The active camera with the highest value is used |
| `follow` | GameObject | GameObject to follow |
| `followOffset` | Vec2 | Added to the position of the target |
| `smoothTime` | number | Seconds to cover about 63% of the distance to the target. 0 follows exactly. From 0 to 60 |
| `deadZone` | Vec2 | Size of the area in which the target moves without moving the camera. At least 0 |
| `bounds` | Rect | The view stays inside this area of the world. No limit if empty |

| Function | Returns | Meaning |
|---|---|---|
| `component:snap()` | nothing | Jumps to the target instead of moving there smoothly. |

### CapsuleCollider

A rectangle with round ends, vertical or horizontal.

It is also a Collider, and has everything listed there.

| Field | Type | Meaning |
|---|---|---|
| `size` | Vec2 | Width and height |
| `offset` | Vec2 | Centre of the shape, relative to the object |
| `isTrigger` | boolean | Detects others without stopping them |

### CharacterController

Moves a character that is stopped by colliders but not pushed by physics.

| Field | Type | Meaning |
|---|---|---|
| `size` | Vec2 | Width and height of the capsule. The height is at least the width |
| `offset` | Vec2 | Centre of the capsule, relative to the object |
| `layer` | string | A collision layer of the project |
| `maxGroundAngle` | number | The steepest surface to stand on, in degrees. From 0 to 89 |
| `snapDistance` | number | How far down the character follows the ground, such as onto a slope. From 0 to 10 |
| `hasGround` | boolean | Turn this off in games seen from above. Every surface is then a wall |
| `grounded` | boolean | The result of the last move. Read-only |

| Function | Returns | Meaning |
|---|---|---|
| `component:move(velocity: Vec2, dt: number)` | MoveResult | Moves by velocity * dt as far as possible. Call it in OnFixedUpdate. |
| `component:dropThrough()` | nothing | Falls through the one-way platforms that the character stands on. |

### CircleCollider

A circle.

It is also a Collider, and has everything listed there.

| Field | Type | Meaning |
|---|---|---|
| `radius` | number | At least 0.005 |
| `offset` | Vec2 | Centre of the shape, relative to the object |
| `isTrigger` | boolean | Detects others without stopping them |

### Collider

Base of everything that is solid or a trigger.

| Field | Type | Meaning |
|---|---|---|
| `layer` | string | A collision layer of the project |
| `friction` | number | How much it slows down what slides on it. 0 is ice. From 0 to 1e+06 |
| `restitution` | number | How strongly it bounces. 0 does not bounce, and 1 keeps all speed. From 0 to 1 |

### PolygonCollider

A convex shape.

It is also a Collider, and has everything listed there.

| Field | Type | Meaning |
|---|---|---|
| `points` | list of Vec2 | 3 to 8 points that form a convex shape |
| `oneWay` | boolean | Blocks only what lands on its top. A trigger never blocks |
| `offset` | Vec2 | Centre of the shape, relative to the object |
| `isTrigger` | boolean | Detects others without stopping them |

### Rigidbody

Lets physics move an object, or lets an object push others.

| Field | Type | Meaning |
|---|---|---|
| `bodyType` | BodyType | dynamic is moved by physics, kinematic by scripts, and static stays in place |
| `mass` | number | From 0.001 to 1e+06 |
| `gravityScale` | number | How strongly gravity acts. 0 floats |
| `linearDamping` | number | How quickly movement slows down. From 0 to 1e+06 |
| `angularDamping` | number | How quickly rotation slows down. From 0 to 1e+06 |
| `fixedRotation` | boolean | Collisions do not turn the body |
| `velocity` | Vec2 | World units per second |
| `angularVelocity` | number | Degrees per second, counterclockwise |

| Function | Returns | Meaning |
|---|---|---|
| `component:applyForce(force: Vec2, point: Vec2 or nil)` | nothing | Pushes for one fixed step. Without a world point, it acts on the centre of mass. |
| `component:applyImpulse(impulse: Vec2, point: Vec2 or nil)` | nothing | Changes the velocity at once by the impulse divided by the mass. |
| `component:applyTorque(torque: number)` | nothing | Turns the body for one fixed step. |
| `component:applyAngularImpulse(impulse: number)` | nothing | Changes the angular velocity at once. |

### SpriteRenderer

Draws an image.

| Field | Type | Meaning |
|---|---|---|
| `sprite` | Texture path | The image to draw |
| `region` | Rect or nil | Part of the image, in pixels from its top left. The whole image if empty |
| `tint` | Color | The image is multiplied by this colour |
| `flipX` | boolean | Mirrors left and right |
| `flipY` | boolean | Mirrors top and bottom |
| `pivot` | Vec2 | The point at the position of the object. [0, 0] is the bottom left |
| `layer` | string | A render layer |
| `order` | integer | Higher values are drawn on top within a layer |

### TextRenderer

Draws text in the world.

| Field | Type | Meaning |
|---|---|---|
| `text` | string | The text to draw |
| `font` | Font path | The default font of the project if empty |
| `size` | number | Height of a line in world units. From 0.001 to 1e+06 |
| `color` | Color |  |
| `align` | TextAlign | The side on which lines are even |
| `wrapWidth` | number | Lines are broken to fit this width in world units. 0 does not break them. At least 0 |
| `pivot` | Vec2 | The point at the position of the object. [0, 0] is the bottom left |
| `layer` | string | A render layer |
| `order` | integer | Higher values are drawn on top within a layer |

### Tilemap

A grid of tiles that is drawn, and solid where its tileset says so.

It is also a Collider, and has everything listed there.

| Field | Type | Meaning |
|---|---|---|
| `tileset` | Tileset path |  |
| `cellSize` | Vec2 or nil | World units per tile. The size of the tile in pixels decides if empty |
| `renderLayer` | string | A render layer |
| `order` | integer | Higher values are drawn on top within a layer |

| Function | Returns | Meaning |
|---|---|---|
| `component:getTile(x: integer, y: integer)` | integer | The number of the tile in a cell, or -1 if it is empty. |
| `component:setTile(x: integer, y: integer, tile: integer)` | nothing | Changes a cell. -1 empties it. Collision changes before the next physics step. |
| `component:worldToCell(position: Vec2)` | integer, integer | The column and the row of the cell at a world position. |
| `component:getTileProperty(x: integer, y: integer, name: string)` | any | A value that the tileset gives to the tile in a cell, or nil. |
| `component:findTiles(name: string, value: any)` | list of Cell | Every cell whose tile has this value, in rows from the bottom up. |

### Transform

Position, rotation, and scale. Every object has one, which cannot be disabled or destroyed.

| Field | Type | Meaning |
|---|---|---|
| `position` | Vec2 | In world units |
| `rotation` | number | In degrees, counterclockwise |
| `scale` | Vec2 |  |
| `worldPosition` | Vec2 | Read-only |
| `worldRotation` | number | Read-only |
| `worldScale` | Vec2 | Read-only |

| Function | Returns | Meaning |
|---|---|---|
| `component:teleport(worldPosition: Vec2)` | nothing | Moves the object without blending, so that it does not streak across the screen. |
| `component:toWorld(point: Vec2)` | Vec2 | Converts a point from local to world space. |
| `component:toLocal(point: Vec2)` | Vec2 | Converts a point from world to local space. |

## Services

### World

| Member | Meaning |
|---|---|
| `World.emit(event, data)` | Sends an event on the world channel. |
| `World.subscribe(self, event, handler)` | Calls handler(self, event) for events on the world channel. Returns the subscription. |
| `World.defineEvent(name, fields)` | Declares an event and the names of its fields. Doing so again with the same fields does nothing. |

### Log

| Member | Meaning |
|---|---|
| `Log.debug(text)` | Writes a message that is only shown in development builds. |
| `Log.info(text)` | Writes a message to the log. |
| `Log.warn(text)` | Writes a warning to the log. |
| `Log.error(text)` | Writes an error to the log. The script continues. |

### Assets

Loads assets ahead of time.

| Function | Returns | Meaning |
|---|---|---|
| `Assets.loadAsync(paths: list of string)` | AssetLoad | Loads assets while the game keeps running, together with those they need. |

### Game

The running game.

| Function | Returns | Meaning |
|---|---|---|
| `Game.quit()` | nothing | Ends the game after the current frame. In the editor, it stops play mode. |

### Input

The actions of the project file, and the mouse.

| Function | Returns | Meaning |
|---|---|---|
| `Input.isDown(action: string)` | boolean | Whether a button action is held now. |
| `Input.wasPressed(action: string)` | boolean | Whether a button action was pressed since the previous frame, or the previous fixed step in OnFixedUpdate. |
| `Input.wasReleased(action: string)` | boolean | Whether a button action was released since the previous frame, or the previous fixed step in OnFixedUpdate. |
| `Input.axis(action: string)` | number | The value of an axis action, from -1 to 1. |
| `Input.vector(action: string)` | Vec2 | The value of a vector action, with a length of at most 1. |
| `Input.mousePosition()` | Vec2 | The position of the pointer in pixels from the top left of the window. |
| `Input.mouseDelta()` | Vec2 | The movement of the pointer in pixels, over the same time as wasPressed. |
| `Input.mouseWheel()` | number | The movement of the wheel, over the same time as wasPressed. Positive is away from the player. |

### Physics

Questions about the physics world, as of the last physics step.

| Field | Type | Meaning |
|---|---|---|
| `gravity` | Vec2 |  |

| Function | Returns | Meaning |
|---|---|---|
| `Physics.raycast(from: Vec2, to: Vec2, options: QueryOptions or nil)` | Hit or nil | The nearest hit on a line, or nil. |
| `Physics.raycastAll(from: Vec2, to: Vec2, options: QueryOptions or nil)` | list of Hit | All hits on a line, nearest first. |
| `Physics.overlapBox(center: Vec2, size: Vec2, options: QueryOptions or nil)` | list of Component | The colliders in a box. |
| `Physics.overlapCircle(center: Vec2, radius: number, options: QueryOptions or nil)` | list of Component | The colliders in a circle. |
| `Physics.overlapPoint(point: Vec2, options: QueryOptions or nil)` | list of Component | The colliders at a point. |
| `Physics.castBox(from: Vec2, to: Vec2, size: Vec2, options: QueryOptions or nil)` | Hit or nil | The nearest hit of a box that moves along a line, or nil. |
| `Physics.castCircle(from: Vec2, to: Vec2, radius: number, options: QueryOptions or nil)` | Hit or nil | The nearest hit of a circle that moves along a line, or nil. |

### Scene

The current scene.

| Function | Returns | Meaning |
|---|---|---|
| `Scene.find(name: string)` | GameObject | The first object with that name in tree order, or nil. |
| `Scene.findAll(name: string)` | list of GameObject | All objects with that name. |
| `Scene.createObject(name: string, parent: GameObject or nil)` | GameObject | Creates an object. OnCreate runs in step 6 of the frame. |
| `Scene.instantiate(path: string, options: InstantiateOptions or nil)` | GameObject | Creates an instance of a prefab. OnCreate runs in step 6 of the frame. |
| `Scene.load(path: string)` | nothing | Changes scene in step 6 of the frame. |
| `Scene.loadAsync(path: string, options: LoadSceneOptions or nil)` | SceneLoad | Loads a scene while the current one keeps running, and then changes to it in step 6 of a frame. |
| `Scene.reload()` | nothing | Loads the current scene again. |
| `Scene.path()` | string | The path of the current scene. |

### Screen

The camera in use and the window. Positions are pixels from the top left, with Y down.

| Function | Returns | Meaning |
|---|---|---|
| `Screen.camera()` | Component | The camera in use, or nil. |
| `Screen.size()` | Vec2 | The size of the window in pixels. |
| `Screen.area()` | Rect | The part of the window that shows the game, without the bars. Its y is the top edge. |
| `Screen.toWorld(point: Vec2)` | Vec2 | The world position of a screen position, as seen in the last frame. |
| `Screen.fromWorld(point: Vec2)` | Vec2 | The screen position of a world position, as seen in the last frame. |

### Time

The time of the game. Units are seconds.

| Field | Type | Meaning |
|---|---|---|
| `delta` | number | Time since the last frame, after time scaling. Read-only |
| `unscaledDelta` | number | Time since the last frame, without scaling or pausing. Read-only |
| `fixedDelta` | number | Length of a fixed step. Read-only |
| `elapsed` | number | Game time since the first scene started. Read-only |
| `timeScale` | number | Speed of game time, from 0 upwards |
| `paused` | boolean | Whether the game is paused. Read-only |

| Function | Returns | Meaning |
|---|---|---|
| `Time.setPaused(paused: boolean)` | nothing | Pauses or resumes from the next frame. |

## Events

### CollisionBegin

Two solid colliders touch.

| Field | Type | Meaning |
|---|---|---|
| `self` | GameObject | The GameObject that receives the event |
| `other` | GameObject | The other GameObject. It may already be destroyed |
| `selfCollider` | Component | The collider or CharacterController of self |
| `otherCollider` | Component | The collider or CharacterController of other |
| `point` | Vec2 |  |
| `normal` | Vec2 | Points away from the other collider |

### CollisionEnd

Two solid colliders stop touching.

| Field | Type | Meaning |
|---|---|---|
| `self` | GameObject | The GameObject that receives the event |
| `other` | GameObject | The other GameObject. It may already be destroyed |
| `selfCollider` | Component | The collider or CharacterController of self |
| `otherCollider` | Component | The collider or CharacterController of other |

### TriggerBegin

A collider enters a trigger.

| Field | Type | Meaning |
|---|---|---|
| `self` | GameObject | The GameObject that receives the event |
| `other` | GameObject | The other GameObject. It may already be destroyed |
| `selfCollider` | Component | The collider or CharacterController of self |
| `otherCollider` | Component | The collider or CharacterController of other |

### TriggerEnd

A collider leaves a trigger.

| Field | Type | Meaning |
|---|---|---|
| `self` | GameObject | The GameObject that receives the event |
| `other` | GameObject | The other GameObject. It may already be destroyed |
| `selfCollider` | Component | The collider or CharacterController of self |
| `otherCollider` | Component | The collider or CharacterController of other |

## Tables

### ReparentOptions

How an object gets another parent.

| Field | Type | Meaning |
|---|---|---|
| `keepLocal` | boolean | Keeps the local transform, which moves the object in the world |
| `index` | integer or nil | The position among the new siblings, starting at 1. The last by default |

### MoveResult

What happened when a character moved.

| Field | Type | Meaning |
|---|---|---|
| `velocity` | Vec2 | What is left after motion into surfaces is removed |
| `grounded` | boolean | Whether the character stands on something |
| `hitWall` | boolean |  |
| `hitCeiling` | boolean |  |
| `groundNormal` | Vec2 | Zero if the character is in the air |
| `groundVelocity` | Vec2 | Of the surface under the character. Zero if it does not move |

### Cell

The place of a tile.

| Field | Type | Meaning |
|---|---|---|
| `x` | integer | The column, which increases to the right |
| `y` | integer | The row, which increases up |

### QueryOptions

Settings of a physics query.

| Field | Type | Meaning |
|---|---|---|
| `layers` | list of string or nil | Names of the layers to include. All by default |
| `includeTriggers` | boolean or nil | Whether to report triggers |
| `ignore` | GameObject | A GameObject to skip, together with its descendants |

### Hit

Something that a physics query found.

| Field | Type | Meaning |
|---|---|---|
| `gameObject` | GameObject |  |
| `collider` | Component | The collider or CharacterController |
| `point` | Vec2 |  |
| `normal` | Vec2 | Points away from the collider |
| `distance` | number | From the start of the query |

### InstantiateOptions

How an instance of a prefab is created.

| Field | Type | Meaning |
|---|---|---|
| `position` | Vec2 or nil | In the parent, or in the world without one |
| `rotation` | number or nil | In degrees, counterclockwise |
| `parent` | GameObject | The top level by default |
| `name` | string or nil | That of the prefab by default |

### LoadSceneOptions

How a scene is loaded in the background.

| Field | Type | Meaning |
|---|---|---|
| `activate` | boolean or nil | Whether to change to the scene as soon as it is ready. True by default |

## Names

Text with one of these values.

| Type | Values |
|---|---|
| BodyType | `"dynamic"`, `"kinematic"`, `"static"` |
| TextAlign | `"left"`, `"center"`, `"right"` |
