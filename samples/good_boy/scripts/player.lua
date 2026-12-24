-- Runs, jumps, and gets hurt.
local game = require("scripts.game")

local Player = {}

local SPEED = 6
local ACCELERATION = 60
local GRAVITY = 32
local JUMP = 12.5
local LOW_JUMP = 5 -- what is left of a jump when the button is released early
local MAX_FALL = 18
local FORGIVENESS = 0.1 -- a jump shortly before landing or after leaving an edge still counts
local BOTTOM = -3
local SAFE_TIME = 1.2 -- seconds after an injury without another one

local function approach(value, target, step)
    if value < target then
        return math.min(value + step, target)
    end
    return math.max(value - step, target)
end

function Player:OnCreate()
    self.body = self:getComponent("CharacterController")
    self.sprite = self:getComponent("SpriteRenderer")
    self.animator = self:getComponent("Animator")
    self.velocity = Vec2.zero
    self.home = self.transform.position
    self.sinceGround = 1
    self.sinceJump = 1
    self.safe = 0
    self.ground = Scene.find("Ground"):getComponent("Tilemap")
    self:subscribe("TriggerBegin", self.onTouch)
end

function Player:OnFixedUpdate(dt)
    local x = approach(self.velocity.x, Input.axis("move") * SPEED, ACCELERATION * dt)
    local y = math.max(self.velocity.y - GRAVITY * dt, -MAX_FALL)

    self.sinceGround = self.body.grounded and 0 or self.sinceGround + dt
    self.sinceJump = Input.wasPressed("jump") and 0 or self.sinceJump + dt
    if self.sinceGround < FORGIVENESS and self.sinceJump < FORGIVENESS then
        y = JUMP
        self.sinceGround = 1
        self.sinceJump = 1
        Audio.playOnce("res://sounds/jump.wav")
    elseif y > LOW_JUMP and not Input.isDown("jump") then
        y = LOW_JUMP
    end

    self.velocity = self.body:move(Vec2(x, y), dt).velocity
    if self.transform.position.y < BOTTOM then
        self:hurt(1)
        self.velocity = Vec2.zero
        self.transform:teleport(self.home)
        return
    end

    self.safe = math.max(self.safe - dt, 0)
    local column, row = self.ground:worldToCell(self.transform.position - Vec2(0, 0.3))
    local damage = self.ground:getTileProperty(column, row, "damage")
    if damage and self.safe == 0 then
        self:hurt(damage)
        self.velocity = Vec2(self.velocity.x, JUMP * 0.7)
    end
end

function Player:OnUpdate()
    local direction = Input.axis("move")
    if direction ~= 0 then
        self.sprite.flipX = direction < 0
    end
    if not self.body.grounded then
        self.animator:play("res://animations/jump.anim")
    elseif math.abs(self.velocity.x) > 0.5 then
        self.animator:play("res://animations/run.anim")
    else
        self.animator:play("res://animations/idle.anim")
    end
    -- Blinks while nothing can hurt it.
    local hidden = self.safe > 0 and self.safe * 10 % 2 < 1
    self.sprite.tint = hidden and Color(1, 1, 1, 0.3) or Color(1, 1, 1, 1)
end

function Player:hurt(damage)
    game.health = game.health - damage
    self.safe = SAFE_TIME
    Audio.playOnce("res://sounds/hurt.wav")
    if game.health <= 0 then
        Scene.reload()
    else
        game.changed()
    end
end

function Player:onTouch(event)
    local bone = event.other:getScript("res://scripts/bone.lua")
    if bone then
        bone:collect()
    end
end

return Player
