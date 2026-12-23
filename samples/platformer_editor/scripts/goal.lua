-- The doghouse. It leads home from a level, and from home back to the first level.
local progress = require("scripts.progress")

local LEVEL = "res://scenes/level1.scene"
local HOME = "res://scenes/home.scene"

local Goal = {}

function Goal:OnCreate()
    self:subscribe("TriggerBegin", self.onTouch)
end

function Goal:onTouch(event)
    if event.other.name ~= "Player" then
        return
    end
    if Scene.path() == LEVEL then
        Log.info("home with " .. progress.coins .. " of " .. progress.total .. " coins")
        Scene.load(HOME)
    else
        Scene.load(LEVEL)
    end
end

return Goal
