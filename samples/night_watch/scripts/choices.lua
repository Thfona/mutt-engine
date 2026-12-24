-- Language and volume, in the main menu and in the pause menu.
local buttons = require("scripts.buttons")
local game = require("scripts.game")

local Choices = {}

function Choices:OnCreate()
    game.settings()
    buttons.connect(self, "Language", function(choices)
        local settings, names = game.settings(), Text.languages()
        for i, name in ipairs(names) do
            if name == Text.language() then
                settings.language = names[i % #names + 1]
                break
            end
        end
        game.saveSettings()
        choices:show()
    end)
    buttons.connect(self, "Sound", function(choices)
        local settings = game.settings()
        -- In quarters, from silence to everything.
        settings.volume = (math.floor(settings.volume * 4 + 0.5) + 1) % 5 / 4
        game.saveSettings()
        choices:show()
    end)
end

function Choices:OnEnable()
    self:show()
end

function Choices:show()
    local label = self.gameObject:findChild("Sound"):findChild("Label"):getComponent("LocalizedText")
    label:setValues({ percent = math.floor(game.settings().volume * 100 + 0.5) })
end

return Choices
