-- The last scene: how many bones the player has found.
local buttons = require("scripts.buttons")
local game = require("scripts.game")

local Ending = {}

function Ending:OnCreate()
    Window.setCursor("visible")
    Audio.playMusic("res://music/menu.ogg", { fade = 1.5 })
    local bones = 0
    for _, best in ipairs(game.progress().best) do
        bones = bones + best
    end
    self.gameObject:findChild("Bones"):getComponent("UIText").text = "You found " .. bones .. " bones"
    buttons.connect(self, "Menu", function()
        Scene.load(game.menu)
    end)
end

return Ending
