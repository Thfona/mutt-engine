-- The pause menu. It stops the time for as long as it is active.
local buttons = require("scripts.buttons")
local game = require("scripts.game")

local Pause = {}

Pause.properties = {
    { "options", Property.object() },
}

function Pause:OnCreate()
    buttons.connect(self, "Resume", self.close)
    buttons.connect(self, "Restart", function()
        Scene.reload()
    end)
    buttons.connect(self, "Options", function(menu)
        menu.options.active = true
    end)
    buttons.connect(self, "Menu", function()
        Scene.load(game.menu)
    end)
    self:subscribe("Cancelled", self.close)
end

function Pause:OnEnable()
    Time.setPaused(true)
    Window.setCursor("visible")
end

function Pause:OnDisable()
    Time.setPaused(false)
    Window.setCursor("hidden")
end

function Pause:close()
    self.gameObject.active = false
end

return Pause
