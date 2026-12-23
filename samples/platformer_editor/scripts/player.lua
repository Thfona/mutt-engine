-- Runs, jumps, and starts over after a fall.
local progress = require("scripts.progress")

local Player = {}

local SPEED = 6
local ACCELERATION = 60
local GRAVITY = 32
local JUMP = 12.5
local LOW_JUMP = 5 -- what is left of a jump when the button is released early
local MAX_FALL = 18
local FORGIVENESS = 0.1 -- a jump shortly before landing or after leaving an edge still counts
local BOTTOM = -8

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
    elseif y > LOW_JUMP and not Input.isDown("jump") then
        y = LOW_JUMP
    end

    self.velocity = self.body:move(Vec2(x, y), dt).velocity
    if self.transform.position.y < BOTTOM then
        self.velocity = Vec2.zero
        self.transform:teleport(self.home)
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

    if Input.wasPressed("quit") then
        Game.quit()
    elseif Input.wasPressed("restart") then
        progress.coins = 0
        Scene.load("res://scenes/level1.scene")
    end
end

function Player:onTouch(event)
    local coin = event.other:getScript("res://scripts/coin.lua")
    if coin then
        coin:collect()
    end
end

return Player
