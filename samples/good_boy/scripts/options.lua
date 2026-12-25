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

-- The choices for the most frames per second. 0 is no limit.
local LIMITS = { 0, 30, 60, 120, 144, 240 }

local function nextLimit(current)
    for _, limit in ipairs(LIMITS) do
        if limit > current then
            return limit
        end
    end
    return 0
end

function Options:OnCreate()
    self:addVolume("Music", "music")
    self:addVolume("Effects", "effects")
    self:addSwitch("Fullscreen", function(settings)
        settings.fullscreen = not settings.fullscreen
    end)
    self:addSwitch("Vertical sync", function(settings)
        settings.vsync = not Window.vsync()
    end)
    self:addSwitch("Frame limit", function(settings)
        settings.maxFps = nextLimit(settings.maxFps)
    end)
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

-- A button that goes on to the next choice.
function Options:addSwitch(row, change)
    local button = self.gameObject:findChild(row):findChild("Switch")
    button:subscribe(self, "Clicked", function(options)
        change(game.settings())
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
    local choices = {
        ["Fullscreen"] = settings.fullscreen and "On" or "Off",
        -- Not every system can turn it off, so this shows what is really the case.
        ["Vertical sync"] = Window.vsync() and "On" or "Off",
        ["Frame limit"] = settings.maxFps > 0 and tostring(settings.maxFps) or "Off",
    }
    for row, text in pairs(choices) do
        self.gameObject:findChild(row):findChild("Label"):getComponent("UIText").text = text
    end
    for _, key in ipairs(KEYS) do
        local binding = Input.bindings(key.action)[key.index]
        self:labelOf(key).text = Input.displayName(binding[key.part or "binding"])
    end
end

return Options
