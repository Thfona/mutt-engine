-- Shows the health and the bones during a level.
local game = require("scripts.game")

local Display = {}

function Display:OnCreate()
    self.bar = self.gameObject:findChild("Bar"):getComponent("UIImage")
    self.count = self.gameObject:findChild("Count"):getComponent("UIText")
    World.subscribe(self, "StatusChanged", self.onChange)
end

function Display:OnStart()
    local level = Scene.find("Level"):getScript("res://scripts/level.lua")
    local title = self.gameObject:findChild("Title")
    title:getComponent("UIText").text = level.title
    self:after(4, function()
        title.active = false
    end)
end

function Display:onChange(event)
    self.bar.fill = event.health / game.maxHealth
    self.count.text = event.bones .. " / " .. game.total
end

return Display
