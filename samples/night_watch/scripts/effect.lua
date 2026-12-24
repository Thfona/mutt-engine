-- Removes an object once all of its particles are gone.
local Effect = {}

function Effect:OnCreate()
    self:subscribe("ParticlesFinished", function(effect)
        effect.gameObject:destroy()
    end)
end

return Effect
