-- Makes a light as restless as a flame.
local Flicker = {}

function Flicker:OnStart()
    self.light = self:getComponent("PointLight")
    self.usual = self.light.intensity
end

function Flicker:OnUpdate()
    local time = Time.elapsed
    self.light.intensity = self.usual * (1 + math.sin(time * 9) * 0.05 + math.sin(time * 23) * 0.04)
end

return Flicker
