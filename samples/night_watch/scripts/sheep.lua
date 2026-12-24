-- Waits to be found, follows the dog, and grazes in the pen.
local game = require("scripts.game")
local herd = require("scripts.herd")
local places = require("scripts.places")
local Walker = require("scripts.walker")

local Sheep = {}

Sheep.properties = {
    { "number", 1, integer = true, min = 1, max = 5, tooltip = "Which of the five sheep it is" },
    { "state", "lost", choices = { "lost", "following", "home" } },
}

local FOLLOW_SPEED = 4.2
local GRAZE_SPEED = 1.2
local SIGHT = 1.6 -- the distance in which a lost sheep notices the dog
local DISTANCE = 1.2 -- to whom it follows

function Sheep:OnStart()
    if self.state == "lost" and (game.progress().home[self.number] or game.isFollowing(self.number)) then
        -- The level has put it somewhere else.
        self.gameObject:destroy()
        return
    end
    self.voice = self:getComponent("AudioSource")
    self.walker = Walker.new(self, { idle = "res://animations/sheep_idle.anim", move = "res://animations/sheep_walk.anim" })
    self:start(self.live)
end

function Sheep:live()
    -- So that they do not all bleat at once.
    Wait.seconds(math.random() * 2)
    while true do
        if self.state == "home" then
            Wait.seconds(3 + math.random() * 5)
            self.walker:goTo(places.randomIn(self.pen))
        else
            self.voice.pitch = 0.9 + self.number * 0.05
            self.voice:play()
            Wait.seconds(self.state == "lost" and 3 or 7 + math.random() * 4)
        end
    end
end

function Sheep:stayIn(pen)
    self.state = "home"
    self.pen = pen
    if self.walker then
        self.walker:goTo(places.randomIn(pen))
    end
end

function Sheep:join()
    self.state = "following"
    herd.add(self)
    Audio.playOnce("res://sounds/found.wav")
    game.say("found")
end

function Sheep:OnUpdate(dt)
    if not self.walker then
        return
    end
    if self.state == "lost" then
        local dog = herd.dog
        if dog and (dog.transform.worldPosition - self.transform.worldPosition):length() < SIGHT then
            self:join()
        end
    elseif self.state == "following" then
        self:follow(dt)
    end
    self.walker:update(self.state == "home" and GRAZE_SPEED or FOLLOW_SPEED, dt)
end

function Sheep:follow(dt)
    local target = herd.leaderOf(self).transform.worldPosition
    if (target - self.transform.worldPosition):length() < DISTANCE then
        self.walker:stop()
        self.wait = 0
        return
    end
    self.wait = (self.wait or 0) - dt
    if self.wait <= 0 then
        self.wait = 0.25
        self.walker:goTo(target)
    end
end

return Sheep
