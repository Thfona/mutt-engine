-- Wanders around its place, chases the dog when it sees it, and runs away from its bark.
local herd = require("scripts.herd")
local Walker = require("scripts.walker")

local Wolf = {}

local WANDER_SPEED = 1.4
local CHASE_SPEED = 3.7 -- the dog is faster, but not in mud
local FLEE_SPEED = 5
local SIGHT = 6.5
local LOSES_SIGHT = 9
local TERRITORY = 13 -- it goes back when the dog has led it further away than this
local BITE = 0.8
local FEAR = 5.5 -- how far away it still hears a bark
local AFRAID_FOR = 4

function Wolf:OnStart()
    self.home = self.transform.worldPosition
    self.voice = self:getComponent("AudioSource")
    self.eyes = self.gameObject:findChild("Eyes"):getComponent("SpriteRenderer")
    self.walker = Walker.new(self, { idle = "res://animations/wolf_idle.anim", move = "res://animations/wolf_run.anim" })
    self.state = "wandering"
    self.wait = 0
    World.subscribe(self, "Barked", self.onBark)
end

function Wolf:OnUpdate(dt)
    local position = self.transform.worldPosition
    local dog = herd.dog.transform.worldPosition
    local away = (dog - position):length()
    self.wait = self.wait - dt

    if self.state == "wandering" then
        if away < SIGHT then
            self:chase()
        elseif self.wait <= 0 and not self.walker:isBusy() then
            self.wait = 1 + math.random() * 3
            self.walker:goTo(self.home + Vec2(math.random() * 6 - 3, math.random() * 6 - 3))
        end
    elseif self.state == "chasing" then
        if away < BITE then
            Audio.playOnce("res://sounds/growl.wav", { position = position })
            herd.dog:hurt(position)
            self:flee(1.5)
        elseif away > LOSES_SIGHT or (position - self.home):length() > TERRITORY then
            self:flee(2)
        elseif self.wait <= 0 then
            self.wait = 0.3
            self.walker:goTo(dog)
        end
    elseif self.wait <= 0 then
        self.state = "wandering"
    end

    local speeds = { wandering = WANDER_SPEED, chasing = CHASE_SPEED, fleeing = FLEE_SPEED }
    self.walker:update(speeds[self.state], dt)
    self.eyes.flipX = self.walker.sprite.flipX
end

function Wolf:chase()
    self.state = "chasing"
    self.wait = 0
    if not self.voice:isPlaying() then
        self.voice:play()
    end
end

-- Runs home, and does not look at the dog for some seconds.
function Wolf:flee(seconds)
    self.state = "fleeing"
    self.wait = seconds
    self.walker:goTo(self.home)
end

function Wolf:onBark(event)
    local from = self.transform.worldPosition - event.position
    if from:length() > FEAR then
        return
    end
    self:flee(AFRAID_FOR)
    -- Away from the dog, also if that is not the way home.
    local way = from:length() > 0.1 and from:normalized() or Vec2(1, 0)
    self.walker:goTo(self.transform.worldPosition + way * 7)
end

return Wolf
