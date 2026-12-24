-- The doghouse at the end of a level.
local game = require("scripts.game")

local Goal = {}

function Goal:OnCreate()
    self:subscribe("TriggerBegin", self.onTouch)
end

function Goal:onTouch(event)
    if event.other.name == "Player" and not self.reached then
        self.reached = true
        Audio.playOnce("res://sounds/home.wav")
        game.finishLevel(game.levelNumber())
    end
end

return Goal
