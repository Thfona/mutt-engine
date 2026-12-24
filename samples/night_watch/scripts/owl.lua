-- Hoots now and then. With several owls, one hears where they sit.
local Owl = {}

function Owl:OnStart()
    local voice = self:getComponent("AudioSource")
    self:start(function()
        while true do
            Wait.seconds(4 + math.random() * 14)
            voice.pitch = 0.9 + math.random() * 0.2
            voice:play()
        end
    end)
end

return Owl
