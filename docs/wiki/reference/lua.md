# Lua reference

Everything that scripts can use in this version of the engine. [The Lua API](https://github.com/Thfona/mutt-engine/blob/main/docs/specs/lua-api.md) explains how it fits together.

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
| `self:start(function)` | Runs function(self) as a task until its first wait. Returns the task. |
| `self:after(seconds, function)` | Calls function(self) once, after a time of the game. It can wait like a task. Returns the task. |
| `self:every(seconds, function)` | Calls function(self) again and again. Calls that a slow frame missed are made up. Returns the task. |

### Subscription

Returned by every `subscribe`.

| Member | Meaning |
|---|---|
| `subscription:cancel()` | Ends the subscription early. |

### Task

Returned by `start`, `after`, and `every`.

| Member | Meaning |
|---|---|
| `task:cancel()` | Ends the task. A task that cancels itself goes on until its next wait. |
| `task:isRunning()` | False once the task has ended. |

### Wait

These only work in a task. They stop it, and the game goes on.

| Member | Meaning |
|---|---|
| `Wait.seconds(seconds)` | Waits for a time of the game. |
| `Wait.unscaledSeconds(seconds)` | Waits for real time, which ignores Time.timeScale and pauses. |
| `Wait.frame()` | Waits until the next frame. |
| `Wait.fixedStep()` | Waits until the next fixed step. |
| `Wait.event(object, event)` | Waits for an event of an object, or of World, and returns it. |
| `Wait.condition(function)` | Waits until the function returns true. It is called once per frame. |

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
| `scene` | LoadedScene | The scene that it belongs to, or nil if it is persistent. Read-only |

| Function | Returns | Meaning |
|---|---|---|
| `object:moveToScene(scene: LoadedScene)` | nothing | Moves an object of the top level to another scene. It is no longer persistent. |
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

### LoadedScene

One of the scenes that are loaded, or were.

| Field | Type | Meaning |
|---|---|---|
| `path` | string | Empty for a scene that was not loaded from a file. Read-only |
| `error` | string or nil | Why the scene did not appear. Read-only |

| Function | Returns | Meaning |
|---|---|---|
| `object:isLoaded()` | boolean | Whether its objects exist. They appear in step 6 of the frame, and are gone after it was unloaded. |
| `object:roots()` | list of GameObject | Its objects at the top level, in order, without persistent ones. |
| `object:unload()` | nothing | Destroys its objects in step 6 of the frame. The last scene cannot be unloaded. |

### PathRequest

A search for a path that is going on.

| Function | Returns | Meaning |
|---|---|---|
| `object:cancel()` | nothing | Ends the search. Its function is not called. |

### SceneLoad

A scene that is loaded in the background.

| Field | Type | Meaning |
|---|---|---|
| `progress` | number | From 0 to 1. Never goes backwards. Read-only |
| `ready` | boolean | Whether the scene can appear without waiting. Read-only |
| `error` | string or nil | Why the scene will not appear. Read-only |
| `scene` | LoadedScene | The new scene, if it is added to the others. Read-only |

| Function | Returns | Meaning |
|---|---|---|
| `object:activate()` | nothing | Lets the scene appear, once it is ready. |

## Components

### Every component

| Member | Meaning |
|---|---|
| `component.gameObject` | The object it belongs to. Read-only. |
| `component.enabled` | Turns the component on or off. |
| `component:destroy()` | Removes the component in step 6 of the frame. |
| `component:isValid()` | False once the component is gone. |

### AmbientLight

The light that is everywhere. Without any light in the world, everything is drawn as it is.

| Field | Type | Meaning |
|---|---|---|
| `color` | Color |  |
| `intensity` | number | From 0 to 8 |

### Animator

Plays an animation clip with the SpriteRenderer of its object.

| Field | Type | Meaning |
|---|---|---|
| `clip` | AnimationClip path | The current clip |
| `states` | AnimationStates path | States that choose the clip. Used instead of a single clip |
| `playOnStart` | boolean | Starts by itself |
| `speed` | number | 1 is normal speed, and 0 freezes |
| `loop` | boolean or nil | The clip decides if empty |
| `state` | string | The name of the current state. Read-only |

| Function | Returns | Meaning |
|---|---|---|
| `component:play(clip: AnimationClip path)` | nothing | Starts a clip. Playing the current clip again does not restart it. |
| `component:restart()` | nothing | Plays the current clip from its first frame. |
| `component:stop()` | nothing | Stops on the current frame. |
| `component:isPlaying()` | boolean | False once a clip without looping has ended. |
| `component:set(parameter: string, value: any)` | nothing | Changes a parameter of the states: a number, or true or false. |
| `component:trigger(parameter: string)` | nothing | Sets a trigger of the states, until a transition uses it or the transitions have been checked. |

### AudioListener

Hears positional sounds, in place of the camera. The one that was enabled last is used.

### AudioSource

Plays one sound at a time.

| Field | Type | Meaning |
|---|---|---|
| `clip` | AudioClip path | The sound |
| `group` | string | The group that controls its volume, such as "effects", "music", or "ui" |
| `volume` | number | How loud it is. From 0 to 1 |
| `pitch` | number | Higher or lower. Also changes the speed. From 0.25 to 4 |
| `loop` | boolean | Repeats until it is stopped |
| `playOnStart` | boolean | Starts by itself |
| `priority` | integer | Higher values are kept when too many sounds play |
| `positional` | boolean | Volume and side depend on the place of the object |
| `minDistance` | number | World units. A positional sound has its full volume up to here. At least 0 |
| `maxDistance` | number | World units. A positional sound is silent from here on. At least 0 |
| `falloff` | AudioFalloff | smooth gets quieter quickly at first |
| `panStrength` | number | 0 keeps a positional sound in the middle. From 0 to 1 |
| `time` | number | The position in seconds. 0 without a sound |

| Function | Returns | Meaning |
|---|---|---|
| `component:play(options: FadeOptions or nil)` | nothing | Starts the sound from its beginning. { fade = 0.5 } fades it in. |
| `component:stop(options: FadeOptions or nil)` | nothing | Stops the sound. { fade = 0.5 } fades it out. |
| `component:pause()` | nothing | Stops the sound for now. It keeps its position. |
| `component:resume()` | nothing | Continues after a pause. |
| `component:fadeTo(volume: number, seconds: number)` | nothing | Changes the volume gradually. |
| `component:isPlaying()` | boolean | False when stopped, paused, or finished. |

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
| `effects` | list of Material path | Materials that change the whole picture of the world, in this order |

| Function | Returns | Meaning |
|---|---|---|
| `component:snap()` | nothing | Jumps to the target instead of moving there smoothly. |

### Canvas

Shows the UI elements below its object on the screen, above the world.

| Field | Type | Meaning |
|---|---|---|
| `referenceSize` | Vec2 | The size that the layout is designed for, in UI units. All of it is always visible |
| `order` | integer | Higher canvases are drawn on top and receive input first |
| `modal` | boolean | Keeps all input from the game and from canvases below |
| `firstFocus` | GameObject | The button that is in focus when the canvas appears |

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

### LocalizedText

Shows a text in the language of the player, in the UIText or TextRenderer on the same object.

| Field | Type | Meaning |
|---|---|---|
| `key` | string | The key of the text in the files of the languages |

| Function | Returns | Meaning |
|---|---|---|
| `component:setValues(values: table)` | nothing | Sets what is inserted into the text. With { count = 3 }, {count} becomes 3. |

### MapObject

What an imported map says about an object: an area, a line, or a place, with values for scripts.

| Field | Type | Meaning |
|---|---|---|
| `kind` | string | What the object stands for, such as chest |
| `size` | Vec2 | In world units. The object is in the middle |
| `points` | list of Vec2 | The corners of a line or a polygon |
| `closed` | boolean | Whether the last point is joined to the first |
| `properties` | list of MapProperty | Values for scripts |

| Function | Returns | Meaning |
|---|---|---|
| `component:get(name: string)` | any | A value that the map gives to this object, or nil. |

### NavGrid

Finds paths across the tilemaps of its object and everything below it.

| Field | Type | Meaning |
|---|---|---|
| `diagonal` | boolean | Allows diagonal steps, which cost 1.41 times as much |
| `costProperty` | string | The tile property that says how much a step onto the tile costs. 1 without it |

| Function | Returns | Meaning |
|---|---|---|
| `component:findPath(from: Vec2, to: Vec2, onPath: function, options: FindPathOptions or nil)` | PathRequest | Searches a path in the background, and calls the function with a NavPath in a later frame, or with nil if there is none. |
| `component:waitForPath(from: Vec2, to: Vec2, options: FindPathOptions or nil)` | NavPath or nil | The same in a task, which waits for the path. |
| `component:isPathClear(path: NavPath, options: PathUnit or nil)` | boolean | Whether every step of a path is still free. |
| `component:costAt(position: Vec2)` | number or nil | The cost of a step onto the tile at a world position, or nil if it is blocked. |

### ParticleEmitter

Moves and draws many small sprites, for fire, dust, or rain.

| Field | Type | Meaning |
|---|---|---|
| `sprite` | Texture path | The image of the particles. They are squares without one |
| `regions` | list of Rect | Parts of the image in pixels. Each particle picks one of them |
| `rate` | number | Particles per second. From 0 to 1e+05 |
| `burst` | integer | Particles that appear at once when it starts. From 0 to 10000 |
| `duration` | number | Seconds until it stops, or starts again. From 0.01 to 3600 |
| `loop` | boolean | Starts again after its duration |
| `playOnStart` | boolean | Starts with the scene. Otherwise, a script calls play |
| `maxParticles` | integer | No new particles appear while there are this many. From 1 to 10000 |
| `shape` | EmitterShape | Where particles appear |
| `shapeSize` | Vec2 | Width and height of the circle or the box. At least 0 |
| `lifetime` | Vec2 | Seconds. Each particle picks a value between the lowest and the highest one. From 0.001 to 3600 |
| `speed` | Vec2 | World units per second, from the lowest to the highest |
| `size` | Vec2 | Height in world units, from the lowest to the highest. At least 0 |
| `rotation` | Vec2 | Degrees at the beginning, from the lowest to the highest |
| `spin` | Vec2 | Degrees per second, from the lowest to the highest |
| `direction` | number | The middle of the directions in degrees. 0 is right, and 90 is up |
| `spread` | number | The whole angle around the direction. 360 is every direction. From 0 to 360 |
| `gravity` | Vec2 | World units per second squared, in the world even if the particles are local |
| `drag` | number | Part of the speed that is lost per second. From 0 to 0.999 |
| `sizeOverLife` | Vec2 | Factors for the size at the beginning and at the end. At least 0 |
| `colors` | list of Color | Up to 8 colours that a particle passes through during its life |
| `space` | ParticleSpace | local moves the particles along with the object |
| `blend` | ParticleBlend | add makes what is behind brighter, for fire and sparks |
| `seed` | integer | The same number gives the same particles each time. 0 is different each time |
| `layer` | string | A render layer |
| `order` | integer | Higher values are drawn on top within a layer |
| `sortOffset` | Vec2 | From the position to the foot, in a layer that is sorted by height |
| `material` | Material path | Draws with a shader of the project |

| Function | Returns | Meaning |
|---|---|---|
| `component:play()` | nothing | Starts from the beginning. Particles that exist live on. |
| `component:stop()` | nothing | Stops emitting. Particles that exist live on. |
| `component:emit(count: integer)` | nothing | Adds particles at once, whether it emits or not. |
| `component:clear()` | nothing | Removes all particles. |
| `component:isAlive()` | boolean | Whether it still emits or has particles. |
| `component:setValue(name: string, value: any)` | nothing | Changes a value of the material for this component only: a number, a Vec2, a Color, or a list of up to four numbers. |
| `component:clearValues()` | nothing | Goes back to the values of the material. |

### PointLight

A round light. As soon as a world has one, everything is dark that no light reaches.

| Field | Type | Meaning |
|---|---|---|
| `color` | Color |  |
| `intensity` | number | From 0 to 8 |
| `radius` | number | World units that the light reaches. From 0 to 1e+06 |
| `falloff` | number | Higher values make the bright middle smaller. From 0.1 to 8 |
| `layers` | list of string | The render layers that it reaches. All of them if empty |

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

### SortGroup

Sorts everything that this object and the objects below draw as one figure, in a layer that is sorted by height.

| Field | Type | Meaning |
|---|---|---|
| `order` | integer | Higher values are drawn on top within a layer |
| `sortOffset` | Vec2 | From the position to the foot, in a layer that is sorted by height |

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
| `sortOffset` | Vec2 | From the position to the foot, in a layer that is sorted by height |
| `material` | Material path | Draws with a shader of the project |

| Function | Returns | Meaning |
|---|---|---|
| `component:setValue(name: string, value: any)` | nothing | Changes a value of the material for this component only: a number, a Vec2, a Color, or a list of up to four numbers. |
| `component:clearValues()` | nothing | Goes back to the values of the material. |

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
| `sortOffset` | Vec2 | From the position to the foot, in a layer that is sorted by height |
| `material` | Material path | Draws with a shader of the project |

| Function | Returns | Meaning |
|---|---|---|
| `component:setValue(name: string, value: any)` | nothing | Changes a value of the material for this component only: a number, a Vec2, a Color, or a list of up to four numbers. |
| `component:clearValues()` | nothing | Goes back to the values of the material. |

### Tilemap

A grid of tiles that is drawn, and solid where its tileset says so.

It is also a Collider, and has everything listed there.

| Field | Type | Meaning |
|---|---|---|
| `tileset` | Tileset path |  |
| `cellSize` | Vec2 or nil | World units per tile. The size of the tile in pixels decides if empty |
| `renderLayer` | string | A render layer |
| `order` | integer | Higher values are drawn on top within a layer |
| `sortOffset` | Vec2 | From the bottom of each row to its foot, in a layer that is sorted by height |
| `material` | Material path | Draws with a shader of the project |
| `opacity` | number | 0 hides the tiles, which stay solid. From 0 to 1 |
| `solid` | boolean | Makes tiles solid that have no collision in their tileset |

| Function | Returns | Meaning |
|---|---|---|
| `component:setValue(name: string, value: any)` | nothing | Changes a value of the material for this component only: a number, a Vec2, a Color, or a list of up to four numbers. |
| `component:clearValues()` | nothing | Goes back to the values of the material. |
| `component:getTile(x: integer, y: integer)` | integer | The number of the tile in a cell, or -1 if it is empty. |
| `component:setTile(x: integer, y: integer, tile: integer, orientation: TileOrientation or nil)` | nothing | Changes a cell. -1 empties it. The orientation is optional, such as { flipX = true, rotation = 90 }. Collision changes before the next physics step. |
| `component:getTileOrientation(x: integer, y: integer)` | TileOrientation or nil | How the tile in a cell is mirrored and turned, or nil if it is empty. |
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

### UIButton

Can be pressed with a pointer, a keyboard, or a gamepad. It sends Clicked to its object, and changes how the UIImage there looks.

| Field | Type | Meaning |
|---|---|---|
| `interactable` | boolean | Whether it can be pressed now |
| `hoverTint` | Color | Laid over the image, as strongly as its opacity, while the pointer is on the button |
| `pressedTint` | Color | Laid over the image while the button is pressed |
| `disabledTint` | Color | Laid over the image while the button cannot be pressed |
| `focusTint` | Color | Laid over the image while the button is in focus |
| `hoverSprite` | Texture path | Replaces the image while the pointer is on the button |
| `pressedSprite` | Texture path | Replaces the image while the button is pressed |
| `disabledSprite` | Texture path | Replaces the image while the button cannot be pressed |
| `focusSprite` | Texture path | Replaces the image while the button is in focus |
| `up` | GameObject | The next button upwards. The nearest if empty |
| `down` | GameObject | The next button downwards. The nearest if empty |
| `left` | GameObject | The next button to the left. The nearest if empty |
| `right` | GameObject | The next button to the right. The nearest if empty |

### UIImage

Draws an image or a plain rectangle in the UI.

| Field | Type | Meaning |
|---|---|---|
| `sprite` | Texture path | A plain rectangle if empty |
| `tint` | Color | The image is multiplied by this colour |
| `border` | list of number | Edges that do not stretch, in pixels of the image: left, top, right, bottom |
| `keepAspect` | boolean | Fits the image inside the element without distorting it |
| `fill` | number | How much of the image is drawn, for example for a health bar. From 0 to 1 |
| `fillDirection` | FillDirection | The direction in which it grows |
| `material` | Material path | Draws with a shader of the project |

| Function | Returns | Meaning |
|---|---|---|
| `component:setValue(name: string, value: any)` | nothing | Changes a value of the material for this component only: a number, a Vec2, a Color, or a list of up to four numbers. |
| `component:clearValues()` | nothing | Goes back to the values of the material. |

### UIRect

The place of a UI element in its parent. It sets the position of the object.

| Field | Type | Meaning |
|---|---|---|
| `horizontal` | HorizontalAnchor | The side of the parent that offset starts from, or stretch |
| `vertical` | VerticalAnchor | The side of the parent that offset starts from, or stretch |
| `offset` | Vec2 | Distance inwards from the sides. For a centred element, to the right and up |
| `size` | Vec2 | In UI units. Ignored in a direction that stretches. At least 0 |
| `margins` | list of number | Gaps in a direction that stretches: left, top, right, bottom |
| `blocksPointer` | boolean | Keeps clicks from what is behind the element, even if it is not a button |

### UIStack

Arranges the UI elements directly below its object in a row or a column.

| Field | Type | Meaning |
|---|---|---|
| `direction` | StackDirection |  |
| `spacing` | number | Gap between two elements |
| `padding` | list of number | Gaps at the edges: left, top, right, bottom |
| `align` | StackAlign | Across the direction |
| `distribute` | StackDistribute | Along the direction. space puts all free room between the elements |
| `fit` | boolean | Makes the stack as large as its contents |

### UIText

Draws text in the UI.

| Field | Type | Meaning |
|---|---|---|
| `text` | string | The text to draw |
| `font` | Font path | The default font of the project if empty |
| `size` | number | Height of a line in UI units. From 0.1 to 10000 |
| `color` | Color |  |
| `align` | TextAlign |  |
| `verticalAlign` | VerticalAlign |  |
| `wrap` | boolean | Breaks lines at the width of the element |
| `overflow` | TextOverflow | shrink reduces the size until the text fits |

### UITextField

One line that the player can type into. The UIText on the same object says how it looks. It sends TextChanged and TextSubmitted to its object.

| Field | Type | Meaning |
|---|---|---|
| `text` | string | What is in the field |
| `placeholder` | string | Shown faintly while the field is empty |
| `maxLength` | integer | The most visible characters that the player can type. 0 is no limit. At least 0 |
| `password` | boolean | Shows dots, and refuses to copy |
| `interactable` | boolean | Whether it can be changed now |
| `caretColor` | Color |  |
| `selectionColor` | Color |  |
| `up` | GameObject | The next element upwards. The nearest if empty |
| `down` | GameObject | The next element downwards. The nearest if empty |
| `left` | GameObject | The next element to the left. The nearest if empty |
| `right` | GameObject | The next element to the right. The nearest if empty |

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

### Audio

Music, sounds without an object, and the volume of groups.

| Function | Returns | Meaning |
|---|---|---|
| `Audio.playOnce(clip: AudioClip path, options: PlayOnceOptions or nil)` | nothing | Plays a sound that no object owns, so it is heard to its end. |
| `Audio.playMusic(clip: AudioClip path, options: MusicOptions or nil)` | nothing | Plays music in place of the current track, also during a change of scene. Does nothing if the clip is already playing. |
| `Audio.stopMusic(options: FadeOptions or nil)` | nothing | Fades out the music, over 1 second by default. |
| `Audio.volume(group: string)` | number | The volume of a group from 0 to 1. "master" affects everything. |
| `Audio.setVolume(group: string, volume: number)` | nothing | Changes the volume of a group, from 0 to 1. "master" affects everything. |

### Game

The running game.

| Function | Returns | Meaning |
|---|---|---|
| `Game.quit()` | nothing | Ends the game after the current frame. In the editor, it stops play mode. |

### Input

The actions of the project file, the mouse, and which device belongs to which player. A player is a number from 1 to 8. Without one, all devices count together.

| Function | Returns | Meaning |
|---|---|---|
| `Input.isDown(action: string, player: integer or nil)` | boolean | Whether a button action is held now. |
| `Input.wasPressed(action: string, player: integer or nil)` | boolean | Whether a button action was pressed since the previous frame, or the previous fixed step in OnFixedUpdate. |
| `Input.wasReleased(action: string, player: integer or nil)` | boolean | Whether a button action was released since the previous frame, or the previous fixed step in OnFixedUpdate. |
| `Input.axis(action: string, player: integer or nil)` | number | The value of an axis action, from -1 to 1. |
| `Input.vector(action: string, player: integer or nil)` | Vec2 | The value of a vector action, with a length of at most 1. |
| `Input.mousePosition()` | Vec2 | The position of the pointer in pixels from the top left of the window. |
| `Input.mouseDelta()` | Vec2 | The movement of the pointer in pixels, over the same time as wasPressed. |
| `Input.mouseWheel()` | number | The movement of the wheel, over the same time as wasPressed. Positive is away from the player. |
| `Input.lastDevice(player: integer or nil)` | string | What was used last: "keyboard", "mouse", or "gamepad". |
| `Input.pressedBy(action: string)` | list of string | The devices that pressed a button action, over the same time as wasPressed. A device is "keyboard", which includes the mouse, or a gamepad, such as "gamepad1". |
| `Input.assignDevice(device: string, player: integer or nil)` | nothing | Gives a device to a player, or to nobody without one. A player can have several. |
| `Input.playerOf(device: string)` | integer or nil | The player that a device belongs to, or nil. |
| `Input.devicesOf(player: integer)` | list of string | The connected devices of a player. Empty if they have lost their gamepad. |
| `Input.pushContext(self: Component, context: string)` | nothing | Activates an input context above the others from the next frame, until popContext or until the script is destroyed. |
| `Input.popContext(self: Component, context: string)` | nothing | Ends an input context that this script has activated, from the next frame. |
| `Input.bindings(action: string)` | list of Binding | The bindings of an action, in order. |
| `Input.listen(self: Component, options: ListenOptions, handler: function)` | nothing | Waits for the next key, button, or stick movement, and calls handler(self, binding) with its name, or with nil if it was the one that cancels. The input does nothing else. |
| `Input.conflicts(action: string, binding: string)` | list of string | The names of other actions in the same context that already use an input. |
| `Input.rebind(action: string, index: integer, binding: string, part: string or nil)` | nothing | Replaces a binding of an action and saves it for the player. The part is "negative" or "positive", for an axis of two inputs. |
| `Input.resetBindings(action: string or nil)` | nothing | Restores the bindings of the project, for all actions if none is given. |
| `Input.displayName(binding: string)` | string | The name of an input for players. Keys are named as on the player's keyboard. |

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

### Save

What the player keeps between two runs of the game.

| Function | Returns | Meaning |
|---|---|---|
| `Save.write(name: string, data: table)` | boolean, string or nil | Saves a table. Returns true, or false and the reason. A table with something that cannot be saved is an error. |
| `Save.read(name: string)` | table or nil, SaveInfo or nil | The table and what is known about the save, or nil if there is no such save. |
| `Save.list()` | list of SaveEntry | All saves, the newest first. |
| `Save.delete(name: string)` | boolean, string or nil | Removes a save and its backup. Returns true, or false and the reason. |

### Scene

The scenes that are loaded. The first one is the main scene.

| Function | Returns | Meaning |
|---|---|---|
| `Scene.find(name: string)` | GameObject | The first object with that name in any scene, in tree order, or nil. |
| `Scene.findAll(name: string)` | list of GameObject | All objects with that name, in all scenes. |
| `Scene.createObject(name: string, parent: GameObject or nil, scene: LoadedScene or nil)` | GameObject | Creates an object. OnCreate runs in step 6 of the frame. |
| `Scene.instantiate(path: string, options: InstantiateOptions or nil)` | GameObject | Creates an instance of a prefab. OnCreate runs in step 6 of the frame. |
| `Scene.load(path: string, options: LoadSceneOptions or nil)` | LoadedScene | Changes scene in step 6 of the frame. With `add`, the others stay, and the result is the new one. |
| `Scene.loaded()` | list of LoadedScene | All loaded scenes, in the order in which they were loaded. |
| `Scene.loadAsync(path: string, options: LoadSceneOptions or nil)` | SceneLoad | Loads a scene while the current one keeps running, and then changes to it in step 6 of a frame. |
| `Scene.reload()` | nothing | Loads the main scene again, in place of all scenes. |
| `Scene.path()` | string | The path of the main scene. |

### Screen

The camera in use and the window. Positions are pixels from the top left, with Y down.

| Function | Returns | Meaning |
|---|---|---|
| `Screen.camera()` | Component | The camera in use, or nil. |
| `Screen.size()` | Vec2 | The size of the window in pixels. |
| `Screen.area()` | Rect | The part of the window that shows the game, without the bars. Its y is the top edge. |
| `Screen.toWorld(point: Vec2)` | Vec2 | The world position of a screen position, as seen in the last frame. |
| `Screen.fromWorld(point: Vec2)` | Vec2 | The screen position of a world position, as seen in the last frame. |

### Text

Texts in the language of the player. The project settings list the languages.

| Function | Returns | Meaning |
|---|---|---|
| `Text.get(key: string, values: table or nil)` | string | The text for a key. With the values { count = 3 }, {count} in the text becomes 3. If the text is missing, this is the one of the default language, or else the key. |
| `Text.language()` | string | The name of the current language. |
| `Text.setLanguage(name: string)` | nothing | Changes the language of every visible text. It is not saved, so keep it with Save if the player chose it. |
| `Text.languages()` | list of string | The names of all languages, in the order of the project. |

### Time

The time of the game. Units are seconds.

| Field | Type | Meaning |
|---|---|---|
| `delta` | number | Time since the last frame, after time scaling. In OnFixedUpdate, use fixedDelta instead. Read-only |
| `unscaledDelta` | number | Time since the last frame, without scaling or pausing. Read-only |
| `fixedDelta` | number | Length of a fixed step. Read-only |
| `elapsed` | number | Game time since the first scene started. Read-only |
| `timeScale` | number | Speed of game time, from 0 upwards |
| `paused` | boolean | Whether the game is paused. Read-only |

| Function | Returns | Meaning |
|---|---|---|
| `Time.setPaused(paused: boolean)` | nothing | Pauses or resumes from the next frame. |

### UI

The focus of menus, for players without a pointer.

| Function | Returns | Meaning |
|---|---|---|
| `UI.focus(object: GameObject)` | nothing | Puts the UIButton or UITextField of an object in focus. |
| `UI.focused()` | GameObject | The object that is in focus, or nil. |
| `UI.clearFocus()` | nothing | Takes the focus away, so that all keys work in the game again. |
| `UI.setPlayer(player: integer or nil)` | nothing | Lets only one player use menus, or everyone without a number. While that player has no device, everyone can use them. |

### Window

The window of the game.

| Function | Returns | Meaning |
|---|---|---|
| `Window.setFullscreen(fullscreen: boolean)` | nothing | Fills the screen, or goes back to a window. In the editor, it only writes a message. |
| `Window.isFullscreen()` | boolean | Whether the game fills the screen. |
| `Window.setCursor(mode: CursorMode)` | nothing | Shows or hides the mouse cursor from the next frame: "visible", "hidden", or "autoHide", which hides it while the mouse is not used. |
| `Window.cursor()` | CursorMode | When the mouse cursor is shown, as in setCursor. |
| `Window.setVsync(on: boolean)` | nothing | Lets each frame wait for the display, which avoids tearing, or not. In the editor, it only writes a message. |
| `Window.vsync()` | boolean | Whether frames wait for the display. Stays true on a system that cannot turn it off. |
| `Window.setMaxFps(fps: integer)` | nothing | Limits the frames per second, or removes the limit with 0. The speed of the game stays the same. In the editor, it only writes a message. |
| `Window.maxFps()` | integer | The limit for the frames per second, or 0 without one. |

## Events

### AnimationEvent

Sent to the object of an Animator when a frame begins that names an event.

| Field | Type | Meaning |
|---|---|---|
| `name` | string | The name in the clip |
| `clip` | AnimationClip path | The clip |

### AnimationFinished

Sent to the object of an Animator when a clip without looping has ended.

| Field | Type | Meaning |
|---|---|---|
| `clip` | AnimationClip path | The clip |

### Cancelled

Sent to the object of a Canvas when the player wants to go back.

| Field | Type | Meaning |
|---|---|---|
| `canvas` | Component | The Canvas |

### Clicked

Sent to the object of a UIButton when it was pressed.

| Field | Type | Meaning |
|---|---|---|
| `button` | Component | The UIButton |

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

### FocusChanged

Sent on the world channel when the window gets or loses the focus.

| Field | Type | Meaning |
|---|---|---|
| `focused` | boolean | Whether the window has the focus now |

### Focused

Sent to the object of a UIButton or UITextField when it came into focus, in any way.

| Field | Type | Meaning |
|---|---|---|
| `button` | Component | The UIButton or UITextField |

### GamepadConnected

Sent on the world channel when a gamepad was connected.

| Field | Type | Meaning |
|---|---|---|
| `name` | string | The name of the gamepad |
| `device` | string | What Input calls it, such as "gamepad1" |
| `player` | integer or nil | The player who gets it because they lost one, or nil |

### GamepadDisconnected

Sent on the world channel when a gamepad was removed.

| Field | Type | Meaning |
|---|---|---|
| `name` | string | The name of the gamepad |
| `device` | string | What Input called it, such as "gamepad1" |
| `player` | integer or nil | The player who has lost it, or nil |

### Hovered

Sent to the object of a UIButton or UITextField when the pointer moved onto it. Focused is sent as well, unless it was in focus already.

| Field | Type | Meaning |
|---|---|---|
| `button` | Component | The UIButton or UITextField |

### LanguageChanged

Sent on the world channel when Text.setLanguage chose another language.

| Field | Type | Meaning |
|---|---|---|
| `language` | string | The name of the new language |

### NavChanged

Sent to the object of a NavGrid when changed tiles make a difference for paths, once per frame.

| Field | Type | Meaning |
|---|---|---|
| `area` | Rect | The world area around the changed tiles |

### ParticlesFinished

Sent to the object of a ParticleEmitter without loop when it has no particles left.

| Field | Type | Meaning |
|---|---|---|
| `emitter` | Component | The ParticleEmitter |

### SoundFinished

Sent to the object of an AudioSource when its sound has ended by itself.

| Field | Type | Meaning |
|---|---|---|
| `source` | Component | The AudioSource |
| `clip` | AudioClip path | The sound that has ended |

### TextChanged

Sent to the object of a UITextField for each change that the player makes.

| Field | Type | Meaning |
|---|---|---|
| `field` | Component | The UITextField |

### TextSubmitted

Sent to the object of a UITextField when the player presses Enter in it.

| Field | Type | Meaning |
|---|---|---|
| `field` | Component | The UITextField |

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

### FadeOptions

How a sound starts or stops.

| Field | Type | Meaning |
|---|---|---|
| `fade` | number or nil | Seconds from silence, or until it |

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

### MapProperty

A value that a map gives to one of its objects. Read it with get.

| Field | Type | Meaning |
|---|---|---|
| `name` | string | The name that get finds it by |
| `text` | string or nil | Only for text, and for files, which are paths in the project |
| `number` | number or nil | Only for numbers |
| `flag` | boolean or nil | Only for true and false |
| `color` | Color or nil | Only for colours |
| `object` | GameObject | Only for references to other objects |

### FindPathOptions

How NavGrid searches a path.

| Field | Type | Meaning |
|---|---|---|
| `size` | integer | How many tiles the unit is wide and high. 1 by default |
| `nearest` | boolean | Whether a target that cannot be reached is replaced by the nearest place that can |
| `maxCost` | number or nil | Gives up beyond this cost |

### NavPath

A path that NavGrid has found.

| Field | Type | Meaning |
|---|---|---|
| `points` | list of Vec2 | World positions, from the start to the end. Those in a straight line are left out |
| `cost` | number | The sum of the costs of all steps |
| `complete` | boolean | False if it only leads near the target |

### PathUnit

Who follows a path.

| Field | Type | Meaning |
|---|---|---|
| `size` | integer | How many tiles the unit is wide and high. 1 by default |

### TileOrientation

How a tile lies in its cell.

| Field | Type | Meaning |
|---|---|---|
| `flipX` | boolean | Mirrors left and right, before it is turned |
| `rotation` | integer | Counterclockwise: 0, 90, 180, or 270 degrees. Only square tiles can lie on their side |

### Cell

The place of a tile.

| Field | Type | Meaning |
|---|---|---|
| `x` | integer | The column, which increases to the right |
| `y` | integer | The row, which increases up |

### PlayOnceOptions

How Audio.playOnce plays a sound.

| Field | Type | Meaning |
|---|---|---|
| `volume` | number | From 0 to 1 |
| `pitch` | number | From 0.25 to 4. Also changes the speed |
| `group` | string | The group that controls its volume |
| `priority` | integer | Higher values are kept when too many sounds play |
| `position` | Vec2 or nil | Where the sound is in the world. Without it, the sound is equally loud everywhere |
| `minDistance` | number | World units. Full volume up to here |
| `maxDistance` | number | World units. Silent from here on |
| `falloff` | AudioFalloff | smooth gets quieter quickly at first |
| `panStrength` | number | From 0, which keeps the sound in the middle, to 1 |

### MusicOptions

How Audio.playMusic plays a track.

| Field | Type | Meaning |
|---|---|---|
| `fade` | number or nil | Seconds. If empty, 1 to replace other music, and otherwise 0 |
| `loop` | boolean | Whether it repeats until it is stopped |

### Binding

One binding of an action. It has either binding, or both negative and positive.

| Field | Type | Meaning |
|---|---|---|
| `binding` | string or nil | The input, such as "key:Space" |
| `negative` | string or nil | The input towards -1, for an axis of two inputs |
| `positive` | string or nil | The input towards 1, for an axis of two inputs |

### ListenOptions

What Input.listen waits for.

| Field | Type | Meaning |
|---|---|---|
| `type` | ActionType | The type of the action that the input is for. It decides what a stick gives: one direction, an axis, or the whole stick |
| `device` | string or nil | "keyboard", "mouse", or "gamepad". Any of them if empty |
| `cancel` | string or nil | An input that stops waiting |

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

### SaveInfo

What is known about a save besides its data.

| Field | Type | Meaning |
|---|---|---|
| `version` | integer | The saveVersion of the project when it was written |
| `time` | number | When it was written, in seconds since 1970, as in os.time |
| `recovered` | boolean | Whether the save was damaged, and this is the one before it |

### SaveEntry

One of the saves that Save.list returns.

| Field | Type | Meaning |
|---|---|---|
| `name` | string | The name that it was written with |
| `version` | integer | The saveVersion of the project when it was written |
| `time` | number | When it was written, in seconds since 1970, as in os.time |

### InstantiateOptions

How an instance of a prefab is created.

| Field | Type | Meaning |
|---|---|---|
| `position` | Vec2 or nil | In the parent, or in the world without one |
| `rotation` | number or nil | In degrees, counterclockwise |
| `parent` | GameObject | The top level by default |
| `scene` | LoadedScene or nil | The scene of an object without a parent. The main scene by default |
| `name` | string or nil | That of the prefab by default |

### LoadSceneOptions

How a scene is loaded.

| Field | Type | Meaning |
|---|---|---|
| `add` | boolean or nil | Whether the scenes that are loaded already stay. False by default |
| `activate` | boolean or nil | In the background only: whether the scene appears as soon as it is ready. True by default |

## Names

Text with one of these values.

| Type | Values |
|---|---|
| AudioFalloff | `"linear"`, `"smooth"` |
| EmitterShape | `"point"`, `"circle"`, `"box"` |
| ParticleSpace | `"world"`, `"local"` |
| ParticleBlend | `"normal"`, `"add"` |
| BodyType | `"dynamic"`, `"kinematic"`, `"static"` |
| TextAlign | `"left"`, `"center"`, `"right"` |
| FillDirection | `"right"`, `"left"`, `"up"`, `"down"` |
| HorizontalAnchor | `"left"`, `"center"`, `"right"`, `"stretch"` |
| VerticalAnchor | `"top"`, `"center"`, `"bottom"`, `"stretch"` |
| StackDirection | `"row"`, `"column"` |
| StackAlign | `"start"`, `"center"`, `"end"`, `"stretch"` |
| StackDistribute | `"start"`, `"center"`, `"end"`, `"space"` |
| VerticalAlign | `"top"`, `"middle"`, `"bottom"` |
| TextOverflow | `"show"`, `"shrink"` |
| CursorMode | `"visible"`, `"hidden"`, `"autoHide"` |
| ActionType | `"button"`, `"axis"`, `"vector"` |
