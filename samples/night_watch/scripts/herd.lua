-- The sheep that walk behind the dog in this scene, in their order.
local game = require("scripts.game")

local herd = { sheep = {}, dog = nil }

function herd.start(dog)
    herd.dog = dog
    herd.sheep = {}
end

-- Whom a sheep follows: the one before it, or the dog.
function herd.leaderOf(sheep)
    local leader = herd.dog
    for _, other in ipairs(herd.sheep) do
        if other == sheep then
            return leader
        end
        leader = other
    end
    return leader
end

function herd.add(sheep)
    herd.sheep[#herd.sheep + 1] = sheep
    if not game.isFollowing(sheep.number) then
        table.insert(game.following, sheep.number)
    end
    game.changed()
end

-- All of them have reached the pen.
function herd.bringHome(pen)
    if #herd.sheep == 0 then
        return
    end
    local progress = game.progress()
    for _, sheep in ipairs(herd.sheep) do
        progress.home[sheep.number] = true
        sheep:stayIn(pen)
    end
    herd.sheep = {}
    game.following = {}
    game.save()
    game.changed()
    game.say("brought", { name = game.name() })
    Audio.playOnce("res://sounds/home.wav")
end

return herd
