# Particles and light

Particles are many small images that live for a moment: dust under feet, sparks, rain, or smoke. Lights turn a scene into an evening or a cave.

## Particles

Add a **Particle Emitter** to an object. While the object is selected, its particles move in the Scene view, and buttons above it restart and stop them. So you can change a value and see what it does.

The most useful properties:

| Property | Use |
|---|---|
| **Sprite**, **Regions** | The image, or several parts of one. Without an image, particles are squares |
| **Rate** | Particles per second, for something that goes on, such as smoke |
| **Burst** | Particles that appear at once, such as an explosion |
| **Loop**, **Duration** | Whether it starts again, and after how many seconds |
| **Lifetime**, **Speed**, **Size** | The lowest and the highest value. Each particle picks one between them |
| **Direction**, **Spread** | Where particles go. 90 is up, and a spread of 360 is every direction |
| **Gravity**, **Drag** | What pulls them, and how fast they slow down |
| **Colors** | The colours of a particle from its beginning to its end. Let the last one be transparent, so that it fades away |
| **Size Over Life** | Factors for the size. 1 and 0 make it shrink to nothing |
| **Space** | In `world`, particles stay behind when the object moves. In `local`, they move along |
| **Blend** | `add` makes what is behind brighter, for fire and sparks |

An effect that several scenes use is best kept as a [prefab](scenes.md).

This script lets dust fly at each jump. `emit` adds particles at once, so the emitter itself needs no rate:

```lua
local Dust = {}

function Dust:OnStart()
    local dust = self.gameObject:addComponent("ParticleEmitter")
    dust.rate = 0
    dust.lifetime = Vec2(0.2, 0.5)
    dust.speed = Vec2(1, 3)
    dust.spread = 180
    dust.size = Vec2(0.05, 0.15)
    dust.sizeOverLife = Vec2(1, 0)
    dust.colors = { Color("#C8B090FF"), Color("#C8B09000") }
    self.dust = dust
end

function Dust:OnUpdate(dt)
    if Input.wasPressed("jump") then
        self.dust:emit(12)
    end
end

return Dust
```

An effect that plays once can remove its object when it is over:

```lua
local Explosion = {}

function Explosion:OnStart()
    local sparks = self.gameObject:addComponent("ParticleEmitter")
    sparks.loop = false
    sparks.rate = 0
    sparks.burst = 60
    sparks.duration = 0.1
    sparks.lifetime = Vec2(0.2, 0.4)
    sparks.speed = Vec2(2, 8)
    sparks.spread = 360
    sparks.blend = "add"
    self:start(function()
        Wait.event(self.gameObject, "ParticlesFinished")
        self.gameObject:destroy()
    end)
end

return Explosion
```

Particles do not collide with anything. One emitter can have up to 10,000, and **Max Particles** says how many. An emitter with a **Seed** looks the same each time.

## Light

As long as a scene has no light, everything is drawn as it is. With the first light, everything becomes dark that no light reaches.

1. Add an **Ambient Light** to an object. It is the light that is everywhere. A dark blue with an **Intensity** of 0.3 is a night.
2. Add a **Point Light** to a lamp. Drag its circle in the Scene view to change its **Radius**.
3. If the scene is too dark to work in, switch off **Show > Lighting**. This changes the Scene view only.

A higher **Falloff** makes the bright middle of a light smaller. Where several lights meet, they are added up.

Some things should not get dark, such as eyes, stars, or a glowing sign. Put them on a layer of their own, and switch off **Lit** for it in **Project settings > Rendering**. The other way round, **Layers** of a light names the layers that it reaches, so a lamp can light the wall and leave the background as it is. All lights of a scene together can reach the layers in at most four different ways.

The background colour of the camera, the UI, and debug drawing are never lit. Lights cast no shadows.

This lamp flickers like a flame:

```lua
local Flame = {}

function Flame:OnStart()
    self.lamp = self.gameObject:addComponent("PointLight")
    self.lamp.color = Color("#FFB060")
    self.lamp.radius = 4
    self.time = 0
end

function Flame:OnUpdate(dt)
    self.time = self.time + dt
    self.lamp.intensity = 1 + 0.1 * math.sin(self.time * 13) + 0.05 * math.sin(self.time * 31)
end

return Flame
```

Images with [shaders of their own](shaders.md) are lit like all others, after the shader has run. Full-screen effects change the picture after it has been lit.
