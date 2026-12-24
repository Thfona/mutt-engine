-- Floats up and down until the player takes it.
local game = require("scripts.game")

local Bone = {}

function Bone:OnStart()
    self.home = self.transform.position
    -- Neighbouring bones move one after another.
    self.time = self.home.x * 0.4
end

function Bone:OnUpdate(dt)
    self.time = self.time + dt
    self.transform.position = self.home + Vec2(0, math.sin(self.time * 4) * 0.1)
end

function Bone:collect()
    game.bones = game.bones + 1
    game.changed()
    -- The bone is about to disappear, so it cannot play the sound itself.
    Audio.playOnce("res://sounds/bone.wav", { pitch = 1 + game.bones * 0.04 })
    self.gameObject:destroy()
end

return Bone
