-- Volume, screen, and keys, in the main menu and in the pause menu.
local buttons = require("scripts.buttons")
local game = require("scripts.game")

local Options = {}

-- The binding of the project file that each row changes. Pairs have two parts.
local KEYS = {
    { row = "Left", action = "move", index = 1, part = "negative", device = "keyboard" },
    { row = "Right", action = "move", index = 1, part = "positive", device = "keyboard" },
    { row = "Jump", action = "jump", index = 1, device = "keyboard" },
    { row = "Pad jump", action = "jump", index = 2, device = "gamepad" },
}

function Options:OnCreate()
    self:addVolume("Music", "music")
    self:addVolume("Effects", "effects")
    self:addFullscreen()
    for _, key in ipairs(KEYS) do
        self:addKey(key)
    end
    buttons.connect(self, "Reset", function(options)
        Input.resetBindings()
        options:show()
    end)
    buttons.connect(self, "Back", self.close)
    self:subscribe("Cancelled", self.close)
end

function Options:OnEnable()
    self:show()
end

function Options:close()
    self.gameObject.active = false
end

function Options:addVolume(row, name)
    local parts = { gameObject = self.gameObject:findChild(row) }
    local function change(button, step)
        local target = parts.gameObject:findChild(button)
        target:subscribe(self, "Clicked", function(options)
            local settings = game.settings()
            -- In tenths, so that adding does not leave 0.7999.
            settings[name] = math.min(math.max(math.floor(settings[name] * 10 + 0.5) + step, 0), 10) / 10
            game.saveSettings()
            options:show()
            Audio.playOnce("res://sounds/click.wav", { group = name == "music" and "music" or "ui" })
        end)
    end
    change("Less", -1)
    change("More", 1)
end

function Options:addFullscreen()
    local button = self.gameObject:findChild("Fullscreen"):findChild("Switch")
    button:subscribe(self, "Clicked", function(options)
        local settings = game.settings()
        settings.fullscreen = not settings.fullscreen
        game.saveSettings()
        options:show()
        Audio.playOnce("res://sounds/click.wav", { group = "ui" })
    end)
end

function Options:addKey(key)
    local button = self.gameObject:findChild(key.row):findChild("Key")
    button:subscribe(self, "Clicked", function(options)
        options:labelOf(key).text = "Press it now"
        Input.listen(options, { type = "button", device = key.device, cancel = "key:Escape" }, function(menu, binding)
            if binding then
                Input.rebind(key.action, key.index, binding, key.part)
            end
            menu:show()
        end)
    end)
end

function Options:labelOf(key)
    return self.gameObject:findChild(key.row):findChild("Label"):getComponent("UIText")
end

-- Updates everything that can have changed.
function Options:show()
    local settings = game.settings()
    for row, name in pairs({ Music = "music", Effects = "effects" }) do
        self.gameObject:findChild(row):findChild("Bar"):getComponent("UIImage").fill = settings[name]
    end
    local switch = self.gameObject:findChild("Fullscreen"):findChild("Label"):getComponent("UIText")
    switch.text = settings.fullscreen and "On" or "Off"
    for _, key in ipairs(KEYS) do
        local binding = Input.bindings(key.action)[key.index]
        self:labelOf(key).text = Input.displayName(binding[key.part or "binding"])
    end
end

return Options
