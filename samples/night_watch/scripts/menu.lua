-- The main menu.
local buttons = require("scripts.buttons")
local game = require("scripts.game")

local Menu = {}

function Menu:OnCreate()
    game.settings()
    Window.setCursor("visible")
    Audio.playMusic("res://music/night.ogg", { fade = 1 })
    self.name = self.gameObject:findChild("Name"):getComponent("UITextField")
    self.name.text = game.progress().name or ""
    self.name.gameObject:subscribe(self, "TextSubmitted", function()
        UI.focus(self.gameObject:findChild("New game"))
    end)
    buttons.connect(self, "New game", function(menu)
        local name = menu.name.text:match("^%s*(.-)%s*$")
        game.startOver(name ~= "" and name or Text.get("name.usual"))
    end)
    local goOn = buttons.connect(self, "Continue", game.goOn)
    goOn:getComponent("UIButton").interactable = game.hasProgress()
    buttons.connect(self, "Quit", function()
        Game.quit()
    end)
end

function Menu:OnStart()
    if game.hasProgress() then
        UI.focus(self.gameObject:findChild("Continue"))
    end
end

return Menu
