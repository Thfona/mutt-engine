# Physics

## Which component to use

| For | Use |
|---|---|
| Ground and walls | A collider without a body, or solid [tiles](tilemaps.md) |
| Crates, balls, and everything that falls and rolls | **Rigidbody** and a collider |
| Players and enemies that walk | **Character Controller** |
| Doors, coins, and areas that only notice others | A collider with **Is Trigger** |
| Lifts and moving platforms | A **Rigidbody** of the type `kinematic` and a collider |

## Characters

A Character Controller moves exactly as its script says, and stops at walls. It walks up slopes, lands on one-way platforms, and is carried by moving ones.

```lua
local Walker = {}

Walker.requires = { "CharacterController" }

Walker.properties = {
    { "speed", 5, min = 0 },
    { "jump", 12, min = 0 },
    { "gravity", 30, min = 0 },
}

function Walker:OnCreate()
    self.body = self:getComponent("CharacterController")
    self.velocity = Vec2.zero
end

function Walker:OnFixedUpdate(dt)
    local up = self.velocity.y - self.gravity * dt
    if self.body.grounded and Input.wasPressed("jump") then
        up = self.jump
    end
    local result = self.body:move(Vec2(Input.axis("move") * self.speed, up), dt)
    -- What is left after walls and the ground have stopped it.
    self.velocity = result.velocity
end

return Walker
```

`body:dropThrough()` lets the character fall through the one-way platform it stands on. Turn off **Has Ground** in games that are seen from above.

## Bodies

```lua
local Ball = {}

Ball.requires = { "Rigidbody", "CircleCollider" }

function Ball:OnCreate()
    self.body = self:getComponent("Rigidbody")
    self:getComponent("CircleCollider").restitution = 0.6
    self:subscribe("CollisionBegin", self.onHit)
end

function Ball:OnStart()
    -- A push. Heavy bodies get less speed from it.
    self.body:applyImpulse(Vec2(2, 6))
end

function Ball:onHit(event)
    if self.body.velocity:length() > 4 then
        Audio.playOnce("res://sounds/click.wav", { volume = 0.5 })
    end
end

return Ball
```

Use `applyForce` in `OnFixedUpdate` for pushes that last, such as wind. Do not move a body by its transform. Set `velocity` instead, or use `transform:teleport` to put it somewhere else.

## Triggers

A trigger notices what comes in and out, and stops nothing:

```lua
local Checkpoint = {}

Checkpoint.requires = { "BoxCollider" }

function Checkpoint:OnCreate()
    self:getComponent("BoxCollider").isTrigger = true
    self:subscribe("TriggerBegin", self.onEnter)
    self:subscribe("TriggerEnd", self.onLeave)
end

function Checkpoint:onEnter(event)
    if event.other.name == "Player" then
        Log.info("The player has reached the checkpoint")
    end
end

function Checkpoint:onLeave(event)
    -- The other object may have left because it was destroyed.
    if event.other:isValid() then
        Log.info(event.other.name .. " has left")
    end
end

return Checkpoint
```

Which layers touch each other is set on the page **Physics** of the project settings.

## Asking what is there

```lua
local Guard = {}

function Guard:OnFixedUpdate()
    local eye = self.transform.worldPosition
    local hit = Physics.raycast(eye, eye + Vec2(8, 0), { layers = { "default", "player" }, ignore = self.gameObject })
    self.seesPlayer = hit ~= nil and hit.gameObject.name == "Player"

    for _, collider in ipairs(Physics.overlapCircle(eye, 2, { includeTriggers = true })) do
        if collider.gameObject.name == "Bone" then
            self.smellsBone = true
        end
    end
end

return Guard
```

**Debug drawing.** Press F3 while a game runs in a development build to see all colliders.
