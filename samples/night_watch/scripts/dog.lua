-- Runs, barks, and gets hurt.
local game = require("scripts.game")

local Dog = {}

local SPEED = 4.6
local FEET = Vec2(0, -0.3)
local BARK_AGAIN = 0.8
local SAFE_TIME = 1.5 -- seconds after an injury without another one
local PUSH = 9

function Dog:OnCreate()
    self.body = self:getComponent("CharacterController")
    self.sprite = self:getComponent("SpriteRenderer")
    self.animator = self:getComponent("Animator")
    self.dust = self.gameObject:findChild("Dust"):getComponent("ParticleEmitter")
    self.lantern = self.gameObject:findChild("Lantern")
    self.flame = self.lantern:getComponent("PointLight")
    self.grid = Scene.find("Map"):getComponent("NavGrid")
    self.velocity = Vec2.zero
    self.push = Vec2.zero
    self.safe = 0
    self.sinceBark = 1
    self:showLantern()
end

function Dog:showLantern()
    self.lantern.active = game.progress().lantern == true
end

function Dog:OnFixedUpdate(dt)
    local way = Vec2(Input.axis("horizontal"), Input.axis("vertical"))
    if way:length() > 1 then
        way = way:normalized()
    end
    -- The same costs as for the paths of the animals. There are none in the house.
    local cost = self.grid:costAt(self.transform.worldPosition + FEET) or 1
    self.push = self.push * math.max(1 - 8 * dt, 0)
    self.velocity = way * (SPEED / cost)
    self.body:move(self.velocity + self.push, dt)
end

function Dog:OnUpdate(dt)
    self.safe = math.max(self.safe - dt, 0)
    self.sinceBark = self.sinceBark + dt
    if Input.wasPressed("bark") and self.sinceBark > BARK_AGAIN then
        self:bark()
    end
    local running = self.velocity:length() > 0.3
    if math.abs(self.velocity.x) > 0.1 then
        self.sprite.flipX = self.velocity.x < 0
    end
    self.animator:play(running and "res://animations/dog_run.anim" or "res://animations/dog_idle.anim")
    if running ~= self.wasRunning then
        self.wasRunning = running
        if running then
            self.dust:play()
        else
            self.dust:stop()
        end
    end
    self.flame.intensity = 1.25 + math.sin(Time.elapsed * 9) * 0.04 + math.sin(Time.elapsed * 23) * 0.03
end

function Dog:bark()
    self.sinceBark = 0
    local position = self.transform.worldPosition
    Audio.playOnce("res://sounds/bark.wav")
    Scene.instantiate("res://prefabs/bark.prefab", { position = position })
    World.emit("Barked", { position = position })
end

function Dog:hurt(from)
    if self.safe > 0 then
        return
    end
    self.safe = SAFE_TIME
    game.health = game.health - 1
    game.changed()
    Audio.playOnce("res://sounds/hurt.wav")
    if game.health <= 0 then
        game.wakeUp()
        return
    end
    local away = self.transform.worldPosition - from
    self.push = (away:length() > 0.01 and away:normalized() or Vec2(1, 0)) * PUSH
    self:start(function()
        for i = 15, 0, -1 do
            self.sprite:setValue("amount", i / 15)
            Wait.seconds(0.03)
        end
        self.sprite:clearValues()
    end)
end

return Dog
