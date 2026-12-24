-- What outlives a change of scene, and what is saved. Every script gets the same table from require.

-- So that the display does not have to know who changes something, or the wolves who barks.
World.defineEvent("StatusChanged", {})
World.defineEvent("Message", { "key", "values" })
World.defineEvent("Barked", { "position" })

local game = {
    menu = "res://scenes/menu.scene",
    farm = "res://scenes/farm.scene",
    ending = "res://scenes/ending.scene",
    sheep = 5,
    maxHealth = 3,
    health = 3,
    following = {}, -- the numbers of the sheep behind the dog, in their order
    entry = "Start", -- the place in the next scene where the dog appears
    message = nil, -- shown in the next scene
}

-- { name = "Bruno", home = { [2] = true }, lantern = true, bridge = false }. `bridge` is whether it still stands.
local progress = nil
local settings = nil

function game.progress()
    if not progress then
        progress = Save.read("progress") or { home = {}, bridge = true }
    end
    return progress
end

function game.hasProgress()
    return game.progress().name ~= nil
end

function game.name()
    return game.progress().name or Text.get("name.usual")
end

local function appearAtHome(message)
    game.following = {}
    game.health = game.maxHealth
    game.entry = "Start"
    game.message = message
    Scene.load(game.farm)
end

function game.startOver(name)
    progress = { name = name, home = {}, bridge = true, lantern = false }
    game.save()
    appearAtHome("hint.house")
end

function game.goOn()
    appearAtHome(not game.progress().lantern and "hint.house" or nil)
end

-- The dog has no strength left. What it has done stays, but the sheep behind it run away.
function game.wakeUp()
    appearAtHome("woke")
end

function game.finish()
    Save.delete("progress")
    Scene.load(game.ending)
end

-- After the ending, which still needs the name.
function game.forget()
    progress = nil
end

function game.save()
    local saved, reason = Save.write("progress", progress)
    if not saved then
        Log.warn("the progress was not saved: " .. reason)
    end
end

function game.countHome()
    local count = 0
    for number = 1, game.sheep do
        count = count + (progress.home[number] and 1 or 0)
    end
    return count
end

function game.isFollowing(number)
    for _, other in ipairs(game.following) do
        if other == number then
            return true
        end
    end
    return false
end

function game.changed()
    World.emit("StatusChanged", {})
end

function game.say(key, values)
    World.emit("Message", { key = key, values = values or {} })
end

-- What the player has chosen in the menus. The first call uses it.
function game.settings()
    if not settings then
        settings = Save.read("settings") or { language = Text.language(), volume = 1 }
        game.applySettings()
    end
    return settings
end

function game.applySettings()
    Audio.setVolume("master", settings.volume)
    Text.setLanguage(settings.language)
end

function game.saveSettings()
    game.applySettings()
    Save.write("settings", settings)
end

return game
