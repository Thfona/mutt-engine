-- What outlives a change of scene, and what is saved. Every script gets the same table from require.

-- The display listens to this, so that nothing else has to know it.
World.defineEvent("StatusChanged", { "health", "bones" })

local game = {
    levels = { "res://scenes/level1.scene", "res://scenes/level2.scene", "res://scenes/level3.scene" },
    menu = "res://scenes/menu.scene",
    ending = "res://scenes/ending.scene",
    maxHealth = 3,
    health = 3,
    bones = 0, -- found in this level
    total = 0, -- hidden in this level
}

-- { level = 2, best = { 5 } }: the level to go on with, and the most bones found in each finished one.
local progress = nil
local settings = nil

function game.progress()
    if not progress then
        progress = Save.read("progress") or { level = 1, best = {} }
    end
    return progress
end

function game.hasProgress()
    return next(game.progress().best) ~= nil
end

function game.startOver()
    progress = { level = 1, best = {} }
    Save.delete("progress")
    Scene.load(game.levels[1])
end

-- Remembers a finished level, and goes to the next one.
function game.finishLevel(number)
    local state = game.progress()
    state.best[number] = math.max(state.best[number] or 0, game.bones)
    state.level = math.min(number + 1, #game.levels)
    local saved, reason = Save.write("progress", state)
    if not saved then
        Log.warn("the progress was not saved: " .. reason)
    end
    Scene.load(game.levels[number + 1] or game.ending)
end

function game.levelNumber()
    for number, path in ipairs(game.levels) do
        if path == Scene.path() then
            return number
        end
    end
end

function game.changed()
    World.emit("StatusChanged", { health = game.health, bones = game.bones })
end

-- What the player has chosen in the options. The first call uses it.
function game.settings()
    if not settings then
        settings = Save.read("settings") or { music = Audio.volume("music"), effects = Audio.volume("effects") }
        if settings.fullscreen == nil then -- also in saves of older versions
            settings.fullscreen = Window.isFullscreen()
        end
        if settings.vsync == nil then
            settings.vsync = Window.vsync()
            settings.maxFps = Window.maxFps()
        end
        game.applySettings()
    end
    return settings
end

function game.applySettings()
    Audio.setVolume("music", settings.music)
    Audio.setVolume("effects", settings.effects)
    Audio.setVolume("ui", settings.effects)
    Window.setFullscreen(settings.fullscreen)
    Window.setVsync(settings.vsync)
    Window.setMaxFps(settings.maxFps)
end

function game.saveSettings()
    game.applySettings()
    Save.write("settings", settings)
end

return game
