# Boxer: physics

Boxer makes objects fall, collide, and notice each other. It uses Box2D, which stays hidden behind it.

## What is in it

| Header | Contents |
|---|---|
| `rigidbody.h`, `collider.h` | The components `Rigidbody`, and the box, circle, capsule, and polygon colliders |
| `character_controller.h` | `CharacterController`, for characters that run, jump, climb slopes, and ride on platforms |
| `physics_service.h` | `Physics` in Lua: gravity, rays, and other searches, and the events for collisions |
| `ground.h` | Finds the ground below an object. The editor uses it to put objects down |
| `outlines.h` | The shapes that the editor and F3 show |

## How to use it

```cpp
bool canSee(corgi::World& world, Vec2 from, Vec2 to) {
    const auto hit = world.service<boxer::PhysicsService>()->raycast(from, to);
    return hit && !hit->has_value();
}
```

Physics runs at a fixed rate, so change velocities in `OnFixedUpdate`. One unit is one metre.

## More

- [Specification](../../docs/specs/boxer.md): all details, and the reasons behind them
- [Physics](https://thfona.github.io/mutt-engine/manual/physics/), in the wiki
