-- Floats up and down until the player takes it.
local progress = require("scripts.progress")

local Coin = {}

function Coin:OnStart()
    self.home = self.transform.position
    -- Neighbouring coins move one after another.
    self.time = self.home.x * 0.4
end

function Coin:OnUpdate(dt)
    self.time = self.time + dt
    self.transform.position = self.home + Vec2(0, math.sin(self.time * 4) * 0.1)
end

function Coin:collect()
    progress.coins = progress.coins + 1
    self.gameObject:destroy()
end

return Coin
