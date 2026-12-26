# Objects and components

```text
World
└── Scene
    └── Object "Player"
        ├── Transform          where it is
        ├── SpriteRenderer     how it looks
        ├── CharacterController
        ├── Script             player.lua
        └── Object "Lamp"      moves along with the player
```

An object has a name, a place, and children. Everything else comes from its components. There are no special kinds of objects, such as "enemy". An enemy is an object with components that make it one.

**Components** hold data and can react to events. **Systems** do the work for all components of a kind at once: one draws every sprite, and another lets every animation go on. **Services** answer questions, such as `Physics.raycast` and `Input.isDown`.

## Places

Each object has a position, rotation, and scale inside its parent. `transform.position` is this local one, and `transform.worldPosition` is the place in the world. When a parent moves, its children move along.

X goes to the right and Y goes up. Angles are in degrees, counterclockwise. One world unit is a metre for physics, and 32 pixels of an image unless the project says otherwise.

## The life of an object

| Moment | Function |
|---|---|
| The object is made, or its scene is loaded | `OnCreate`, then `OnEnable` |
| Before its first update | `OnStart` |
| Again and again | `OnFixedUpdate`, `OnUpdate` |
| It is switched off or on | `OnDisable`, `OnEnable` |
| It is destroyed, or its scene ends | `OnDisable`, then `OnDestroy` |

When a scene is loaded, all of its objects exist before the first `OnCreate` runs. Use `OnCreate` to get what belongs to the object itself, and `OnStart` for everything that needs others.

An object is active only if all objects above it are. Switching off a menu switches off everything in it.

## Events

An event is a message with a name and some values. It is sent to one object, or to the whole world, and whoever has subscribed receives it. Physics, animations, and menus use them to say what has happened.

If a function that receives an event sends another one, that one waits until the first is finished. A subscription ends together with the component that made it.

## In files

A scene file lists its objects with their components, and only the properties that differ from the default. Every object and component has an ID, a long random number. References between objects use it, so names can change freely.

A prefab is the same kind of file with one object at the top. A scene that uses it stores which prefab it is and what is different in this instance, so a change to the prefab reaches all of them.

The details are in the specification of [objects and scenes](https://github.com/Thfona/mutt-engine/blob/main/docs/specs/corgi.md), and those of [descriptions and files](https://github.com/Thfona/mutt-engine/blob/main/docs/specs/collie.md).
