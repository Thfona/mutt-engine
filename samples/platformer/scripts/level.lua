-- Counts the coins of a level when it starts.
local progress = require("scripts.progress")

local Level = {}

function Level:OnStart()
    progress.coins = 0
    progress.total = #Scene.findAll("Coin")
    Log.info("find the doghouse! There are " .. progress.total .. " coins on the way")
end

return Level
