-- Tells the dog what to do, and gives it the lantern.
local game = require("scripts.game")

local Farmer = {}

Farmer.properties = {
    { "talk", Property.object() },
}

function Farmer:OnUpdate()
    local dog = Scene.find("Dog")
    local away = (dog.transform.worldPosition - self.transform.worldPosition):length()
    if away > 3 then
        self.greeted = false
    elseif away < 1.9 and not self.greeted then
        self.greeted = true
        self:greet(dog)
    end
end

function Farmer:greet(dog)
    local talk = self.talk:getScript("res://scripts/talk.lua")
    local progress = game.progress()
    if progress.lantern then
        talk:say({ "farmer.more" }, { count = game.sheep - game.countHome() })
        return
    end
    talk:say({ "farmer.1", "farmer.2", "farmer.3" }, { name = game.name() }, function()
        progress.lantern = true
        game.save()
        dog:getScript("res://scripts/dog.lua"):showLantern()
        Audio.playOnce("res://sounds/found.wav")
        local device = Input.lastDevice() == "gamepad" and 2 or 1
        game.say("hint.bark", { key = Input.displayName(Input.bindings("bark")[device].binding) })
    end)
end

return Farmer
