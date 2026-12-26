# Boxer: Physics

| | |
|---|---|
| Target | `mutt_boxer` |
| First needed | M0 |
| Depends on | Basenji, Beagle, Collie, Corgi |
| Third-party | Box2D 3.2.0 (private) |

Boxer wraps Box2D and provides rigid bodies, colliders, queries, and a character controller. No Box2D type appears in its public headers or in Lua.

## 1. Simulation

Each `World` has one Box2D world. It advances in step 3 of the frame at a fixed rate, 60 Hz by default, with four Box2D sub-steps. For each fixed step:

1. Components run `OnFixedUpdate`.
2. Changed transforms are sent to Box2D.
3. Box2D steps.
4. New poses are written back to the transforms.
5. Collision and trigger events are delivered.

Gravity is `[0, -10]` unless the project file says otherwise.

Box2D is documented as deterministic across thread counts and 64-bit platforms when compiler settings are left alone. The engine keeps its recommended settings. The SRS does not require identical results across platforms, so this is a benefit and not a promise.

## 2. Bodies and colliders

| `Rigidbody` property | Default |
|---|---|
| `bodyType` | `dynamic` (or `kinematic`, `static`) |
| `mass` | 1 |
| `gravityScale` | 1 |
| `linearDamping`, `angularDamping` | 0 |
| `fixedRotation` | `false` |
| `velocity`, `angularVelocity` | 0, not saved |

Methods: `applyForce`, `applyImpulse`, `applyTorque`, and `applyAngularImpulse`. Forces and impulses act on the centre of mass unless a world point is given.

| Collider | Shape |
|---|---|
| `BoxCollider` | `size` |
| `CircleCollider` | `radius` |
| `CapsuleCollider` | `size`, vertical or horizontal |
| `PolygonCollider` | 3 to 8 points forming a convex shape |

All colliders have `offset`, `layer`, and `isTrigger`. In M1, they also have [`friction` and `restitution`](#71-m1-materials).

- A collider belongs to the nearest active `Rigidbody` or `CharacterController` on its object or an ancestor. With none, it is static. An object with both a controller and a `Rigidbody` is moved by its controller, and a warning is logged.
- `mass` is spread over the solid colliders of the body, so their shapes decide where its centre is.
- Forces and impulses only affect dynamic bodies. A kinematic body keeps moving at its `velocity` and `angularVelocity`, and a script that sets its transform in the same step wins.
- When `bodyType` changes, `velocity` and `angularVelocity` stay as they are at that moment. A resting body stays at rest, and a falling one that becomes kinematic goes on at the same speed.
- A `Rigidbody` can be added, disabled, enabled, or destroyed during play. Its colliders then move to the body that they belong to now, and the mass of the others is spread again.
- Other modules derive from the C++ class `Collider`, which describes its shapes as plain data: circles, capsules, polygons, and closed outlines. When some of them change, the others keep their contacts.
- Colliders use the object's world scale. Circles and capsules use the larger axis.
- A dynamic body does not pass through thin static walls, because Box2D's continuous collision is on.
- A body whose object is too far away for physics, or at an undefined place, stays where it was, and an error is logged.

### 2.1 Who owns the transform

| Body | Owner | If gameplay code sets the transform |
|---|---|---|
| Dynamic | Physics | The body teleports, keeps its velocity, and is not blended |
| Kinematic | Gameplay | The body moves there during the next step and pushes what it meets |
| Static | Gameplay | The body is moved. Slow if done every frame |
| Character | The controller | The character teleports |

A dynamic body can be a child object. Physics controls its world pose, and the local values are recalculated.

## 3. Layers

The project file lists up to 32 layers and the pairs that ignore each other. All other pairs interact, and the rule always applies both ways.

Each layer is one bit in Box2D's 64-bit collision filter. Bit 63 is reserved for character movement (§5), and bit 62 for one-way platforms (§7.3). Bit 61 is the category of queries. Every shape has it in its mask, so queries also find colliders whose layer interacts with nothing.

The first layer is used for a collider with an unknown layer name, and an error is logged. Without a `layers` list, there is one layer called `default`.

## 4. Events and queries

| Event | When |
|---|---|
| `CollisionBegin`, `CollisionEnd` | Two solid colliders touch or separate |
| `TriggerBegin`, `TriggerEnd` | A collider enters or leaves a trigger |

Each event is sent to both objects, with `self` and `other` filled in from the receiver's side, and once to the world channel. It includes both colliders. `CollisionBegin` also has a point and a normal. If an object is destroyed while touching another, the other still receives an end event, and `other` may be an invalid handle.

- `self` and `other` are the objects that have the colliders, which can be children of the object with the `Rigidbody`. For a character, the collider is its `CharacterController`.
- The normal points away from the other collider.
- A collider with several shapes, such as a tilemap, sends one event when the first shape touches and one when the last separates.
- Triggers also report static colliders and other triggers. Layers can exclude them.

| Query | Returns |
|---|---|
| `raycast`, `raycastAll` | Nearest hit, or all hits sorted by distance |
| `overlapBox`, `overlapCircle`, `overlapPoint` | Colliders in the area |
| `castBox`, `castCircle` | Nearest hit along a path |

Every query takes optional settings:

| Setting | Default | Meaning |
|---|---|---|
| `layers` | All | Names of the layers to include |
| `includeTriggers` | `false` | Also report triggers |
| `ignore` | None | A GameObject to skip, together with its descendants |

- A hit has `gameObject`, `collider`, `point`, `normal`, and `distance`.
- Boxes in queries are not rotated.
- Each collider is reported once. A query that starts inside a collider hits it at distance 0, and its normal may be zero.
- Queries see the world as of the last physics step. `Physics.gravity` can be read and changed.
- An unknown layer name is an error.

## 5. Character controller

`CharacterController` moves a capsule under direct control. It uses Box2D's geometric mover, which the SRS asks to be evaluated first. Box2D describes this feature as experimental, so it should be prototyped early.

```lua
function Player:OnFixedUpdate(dt)
    local velocity = self.velocity + Vec2(0, -40 * dt)
    local result = self.controller:move(velocity, dt)
    velocity = result.velocity               -- motion into surfaces removed
    if result.grounded and Input.wasPressed("jump") then
        velocity = Vec2(velocity.x, 14)
    end
    self.velocity = velocity
end
```

`move` takes a velocity and a time step. It returns the velocity left after collisions, along with `grounded`, `hitWall`, `hitCeiling`, and `groundNormal`. The script applies gravity itself.

| Property | Default | Meaning |
|---|---|---|
| `size` | `[0.8, 1.8]` | Width and height of the capsule. The height must be at least the width |
| `offset` | `[0, 0]` | Centre of the capsule, relative to the object |
| `layer` | `"default"` | Collision layer |
| `maxGroundAngle` | `50` | Steepest surface that counts as ground, in degrees |
| `grounded` | | Result of the last `move`. Read-only |

`move` belongs in `OnFixedUpdate`. Calling it elsewhere works but moves the character outside the fixed step, so development builds log a warning.

**Algorithm.** Repeat up to five times, stopping when movement is negligible:

1. Collect nearby surfaces with `b2World_CollideMover`.
2. Find the best allowed position with `b2SolvePlanes`. This also pushes the capsule out of overlaps.
3. Move towards it with `b2World_CastMover`, so a fast character cannot skip a wall.

Finally, `b2ClipVector` removes motion into the surfaces.

The prototype showed that two details are needed to cross tile seams at a constant speed:

- The capsule rests 0.0025 units above a surface. If it touches, the movement cast stops at every joint between two shapes that form one flat surface.
- Near such a joint, the capsule also finds the corner of the next shape, with a slanted normal that acts like a bump. A corner is ignored if it lies on another surface that the capsule is closer to.

**Surfaces.** A surface within `maxGroundAngle` of level, 50° by default, is ground. A surface facing down is a ceiling. Anything else is a wall.

**Hidden body.** The mover is only a set of queries, so triggers and crates cannot detect it. Each controller therefore keeps a hidden kinematic capsule in the physics world and moves it to match (DEC-032). Colliders of the character's child objects are attached to the same hidden body, so they follow the character and do not stop it. It sets off triggers and stops dynamic bodies from passing through the character. Walking into a crate does not push it; a script can apply an impulse when `CollisionBegin` arrives.

The character must not collide with its own hidden body. The filter handles this:

| Shape or query | Category bits | Mask bits |
|---|---|---|
| Solid collider | Its layer | Layers it interacts with, plus bit 63 |
| Trigger | Its layer | Layers it interacts with, without bit 63 |
| Hidden body and colliders attached to it | Its layer | Layers it interacts with, without bit 63 |
| Character movement query | Bit 63 only | Layers the character interacts with |

Box2D accepts a query only if each side's category appears in the other's mask, so movement queries never see hidden bodies or triggers. Triggers need this because Box2D's mover queries do not skip sensors by themselves. As a side effect, characters do not block each other (DEC-033). They can still detect each other with triggers.

Contacts found while moving produce the usual collision events. Box2D's own contact events for hidden bodies are ignored, to avoid duplicates.

## 6. Debug drawing

The `physics` channel shows collider outlines coloured by body type, triggers, contacts, and character ground normals. It can be toggled while a development build runs, with [F3 in Whippet](whippet.md#2-startup). Outlines come from component properties, so they also appear in [edit mode](mutt.md#23-edit-mode). `colliderOutlines` returns them as plain lines, which the editor draws in release builds too. Contacts and ground normals need a running simulation.

`distanceToGround` tells how far an object can go straight down until it rests on something solid. It follows the rules of the simulation for layers, triggers, one-way shapes, outlines, and the gap below a character, but also calculates only with component properties. The editor uses it for [Drop to ground](shepherd.md#97-m3-drop-to-ground).

## 7. Later milestones

### 7.1 M1: Materials

Every collider and `Tilemap` gains two properties:

| Property | Default | Range | Meaning |
|---|---|---|---|
| `friction` | 0.6 | 0 and above | 0 is ice |
| `restitution` | 0 | 0 to 1 | 0 does not bounce, and 1 keeps all speed |

The defaults are Box2D's own, and M0 uses the same values, so existing scenes behave as before. When two colliders touch, Box2D's default rules combine their values. Changes apply from the next fixed step, also to colliders that already touch, and wake sleeping bodies.

Character controllers ignore both, because their movement is set directly. Shared material assets are not planned, since copying a component does the same job.

### 7.2 M2: Slopes

`CharacterController` gains `snapDistance`, 0.2 world units by default. `move` changes in three ways:

1. **Keeping speed.** If the character was grounded and is not moving upwards, its sideways movement is turned to follow the ground. Walking speed is then the same uphill, downhill, and on the flat.
2. **Standing still.** On walkable ground, downward velocity is removed before moving. Gravity therefore never makes a character creep down a gentle slope.
3. **Snapping.** If the character was grounded and has just left the ground without moving upwards, `b2World_CastShape` looks down by `snapDistance`. If the first thing it finds is walkable ground, the character is placed on it and stays `grounded`.

While the character is grounded, the `velocity` that `move` returns has no vertical part, and `x` is the speed along the ground. A script that keeps this velocity therefore does not turn walking uphill into a jump. Surfaces that are too steep act like vertical walls for a character that walks, so it does not climb them for a moment before it slides down.

A jump has upward velocity, so it is never cancelled by snapping. On ground steeper than `maxGroundAngle`, none of this applies: the character is not grounded, and gravity slides it down.

**Games seen from above.** These rules assume that down is towards the ground. In a top-down game, a wall below the character would count as ground, and the character would stick to slanted walls. `hasGround`, `true` by default, turns this off (DEC-068). When it is `false`, every surface is a wall, `grounded` is always `false`, and the three changes above, one-way platforms, and moving platforms do not apply.

Slope tiles join their neighbours without catching, as described in [dachshund.md §5.4](dachshund.md#54-m2-slopes-and-one-way-tiles).

### 7.3 M2: One-way platforms

`BoxCollider` and `PolygonCollider` gain `oneWay`, `false` by default. Such a collider blocks only what lands on it from above, meaning from the direction its own up axis points, with a tolerance of 45 degrees. Everything else passes through.

**Characters.** Box2D's movement cast cannot skip single shapes, so one-way colliders are kept out of the normal queries and checked separately (DEC-062). Bit 62 is reserved for this, next to bit 63:

| Shape or query | Category bits | Mask bits |
|---|---|---|
| One-way collider | Its layer | Layers it interacts with, plus bit 62, without bit 63 |
| One-way query | Bit 62 only | Layers the character interacts with |

`move` adds these steps:

1. Before moving, it collects the one-way shapes that the capsule is inside of. They are ignored until the next `move`, because the character is passing through them.
2. In each round, the surfaces of the other one-way shapes join those of solid ones in `b2SolvePlanes` if they face the platform's up direction.
3. `b2World_CastShape` looks along the movement using the one-way query. Unlike the movement cast, it reports every shape it hits, so those that do not block can be skipped. The nearest valid hit limits the movement.

A character is not inside of a platform if it is deeper by no more than the platform itself moved in the last step. A platform that rises quickly would otherwise pass through a character that is about to land on it.

`controller:dropThrough()` ignores the one-way platforms the character is standing on until it no longer overlaps them.

**Rigid bodies.** One-way colliders turn on Box2D's pre-solve callback. It removes a contact, by setting its point count to zero, unless the surface faces up and the body is no deeper inside than it moved in the last step. A body that has landed stays until the contact ends, because Box2D pushes it out over several steps. A second callback does the same for bodies so fast that Box2D predicts their impact. In M2, Box2D still uses one worker, so the callbacks run on the main thread.

A one-way collider that is also a trigger is only a trigger, and blocks nothing. Raycasts and overlap queries see one-way colliders like any others.

The prototype confirmed the approach. It added the allowance for platforms that move, and the memory of bodies that have landed.

### 7.4 M2: Moving platforms

A character standing on a body moves with it (PHY-022). `move` remembers which body the character stands on. After each physics step, before the new poses are stored:

1. Boxer compares that body's pose before and after the step, and works out how far the middle of the capsule's lower end moved with it. This includes rotation, although the character itself stays upright. Using the middle, and not the point where they touch, keeps the character at the same place of a platform that turns.
2. The character is moved by that distance with the same algorithm as `move`, so a wall or ceiling still stops it.

Doing this after the step has two benefits. The order in which the platform's script and the character's script run does not matter, and both are blended the same way when drawn, so the character does not jitter.

- It works for kinematic and dynamic bodies. A platform is usually a kinematic `Rigidbody` that a script moves in `OnFixedUpdate`.
- `teleport` on a platform leaves the character behind.
- The result of `move` gains `groundVelocity`, the velocity of the surface under the character. A jump does not keep the platform's speed by itself, but a script can add it:

  ```lua
  if result.grounded and Input.wasPressed("jump") then
      velocity = Vec2(velocity.x + result.groundVelocity.x, 14)
  end
  ```

- A character pressed between a platform and a ceiling stays where it is and overlaps the platform, until there is room to push it out. If it gets more than halfway through the platform, it comes out on the other side.

## 8. Tests

- In M2: a character with no input keeps its place on a platform that moves sideways, moves up and down, or rotates. The result is the same whichever script runs first.
- In M2: a wall stops a character that a platform carries into it. A rising one-way platform carries the character.

- Each body type responds correctly to gravity, forces, and collisions. An impulse on a known mass gives the expected velocity.
- A fast body stops at a thin wall. A fast character does too.
- Triggers report entry and exit without affecting movement, for rigid bodies and characters.
- Layers that ignore each other pass through, and queries respect layers.
- Ground, wall, and ceiling are reported correctly in a test room.
- A character is not blocked by its own hidden body or by triggers.
- The same scene simulated at 30 FPS and 144 FPS gives the same result after the same number of fixed steps.
- Transform ownership matches §2.1 for every body type.
- In M2: a character walks up and down a slope at constant speed without losing contact, stands still on it without creeping, and slides down a steeper one. Jumping from a slope works.
- In M3: a character that is placed with `distanceToGround` stays there when the game runs, on flat ground and on slopes.
- In M2: with `hasGround` off, a character slides along a slanted wall the same way in every direction.
- In M2: a character jumps up through a one-way platform, lands on it, and drops through it. A crate thrown from below passes through and then lands. Walking into its side has no effect.
- In M1: a body slides further with lower friction and bounces higher with higher restitution.

## 9. Requirements owned

| Requirement | Where |
|---|---|
| TEC-003 | §1 |
| PHY-002 | Introduction and [mutt.md §1.3](mutt.md#13-hiding-third-party-libraries) |
| PHY-003 | §2 |
| PHY-004 | §2 |
| PHY-005 | §2 |
| PHY-006 | §2 |
| PHY-007 | §2, §4 |
| PHY-008 | §4 |
| PHY-009 | §7.1 |
| PHY-010 | §2 |
| PHY-011 | §4 |
| PHY-012 | §1 |
| PHY-013 | §2.1 |
| PHY-014 | §1 and [corgi.md §2.1](corgi.md#21-poses-for-rendering) |
| PHY-015 | §5 |
| PHY-016 | §5 |
| PHY-017 | §6 |
| PHY-018 | §3 |
| PHY-019 | §7.3 |
| PHY-020 | §7.2 |
| PHY-022 | §7.4 |
