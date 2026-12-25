# Poodle: animation

Poodle plays animations made of single pictures, and changes between them when the game says so.

## What is in it

| Header | Contents |
|---|---|
| `animator.h` | `Animator`, the component that plays clips, and its events |
| `clip.h` | `Clip`, the frames of one animation, from a `.anim` file |
| `states.h` | `AnimationStates`, which says when one clip follows another, from an `.animator` file |

## How to use it

In Lua, with states that depend on a parameter called `speed`:

```lua
self.animator:set("speed", math.abs(velocity.x))
```

Without states, `play` starts a clip directly. Clips and states are made in the editor.

## More

- [Specification](../../docs/specs/poodle.md): all details, and the reasons behind them
- [Animation](https://thfona.github.io/mutt-engine/manual/animation/), in the wiki
