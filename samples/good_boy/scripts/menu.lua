-- The main menu.
local buttons = require("scripts.buttons")
local game = require("scripts.game")

local Menu = {}

Menu.properties = {
    { "options", Property.object() },
}

function Menu:OnCreate()
    game.settings()
    Window.setCursor("visible")
    Audio.playMusic("res://music/menu.ogg", { fade = 1 })
    local goOn = buttons.connect(self, "Continue", function()
        Scene.load(game.levels[game.progress().level])
    end)
    goOn:getComponent("UIButton").interactable = game.hasProgress()
    buttons.connect(self, "New game", game.startOver)
    buttons.connect(self, "Options", function(menu)
        menu.options.active = true
    end)
    buttons.connect(self, "Quit", function()
        Game.quit()
    end)
end

function Menu:OnStart()
    if not game.hasProgress() then
        UI.focus(self.gameObject:findChild("New game"))
    end
end

return Menu
