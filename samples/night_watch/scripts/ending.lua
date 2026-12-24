-- The last scene. All sheep are home.
local buttons = require("scripts.buttons")
local game = require("scripts.game")

local Ending = {}

function Ending:OnCreate()
    Window.setCursor("visible")
    Audio.playMusic("res://music/night.ogg", { fade = 2 })
    self.gameObject:findChild("Title"):getComponent("LocalizedText"):setValues({ name = game.name() })
    buttons.connect(self, "Menu", function()
        game.forget()
        Scene.load(game.menu)
    end)
end

return Ending
