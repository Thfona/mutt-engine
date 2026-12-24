-- Starts a level, and opens the pause menu.
local game = require("scripts.game")

local Level = {}

Level.properties = {
    { "title", "" },
    { "pauseMenu", Property.object() },
    { "options", Property.object() },
}

function Level:OnCreate()
    game.settings()
    Window.setCursor("hidden") -- until the pause menu needs it
    game.health = game.maxHealth
    game.bones = 0
    game.total = #Scene.findAll("Bone")
    Audio.playMusic("res://music/walk.ogg", { fade = 1.5 })
end

function Level:OnStart()
    self.pauseMenu:getScript("res://scripts/pause.lua").options = self.options
    game.changed()
end

function Level:OnUpdate()
    if Input.wasPressed("pause") then
        self.pauseMenu.active = true
    end
end

return Level
