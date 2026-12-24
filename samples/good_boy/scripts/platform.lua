-- Moves back and forth, and carries what stands on it.
local Platform = {}

Platform.properties = {
    { "travel", Vec2(6, 0), tooltip = "How far it goes from its place in the scene" },
    { "speed", 2.5, min = 0.1, tooltip = "Units per second" },
    { "rest", 0.8, min = 0, tooltip = "Seconds at both ends" },
}

function Platform:OnCreate()
    self.body = self:getComponent("Rigidbody")
    self.from = self.transform.position
    self.to = self.from + self.travel
    self.wait = self.rest
end

function Platform:OnFixedUpdate(dt)
    if self.wait > 0 then
        self.wait = self.wait - dt
        self.body.velocity = Vec2.zero
        return
    end
    local way = self.to - self.transform.position
    if way:length() > self.speed * dt then
        self.body.velocity = way:normalized() * self.speed
    else
        -- The last step is shorter, so that it stops exactly at the end.
        self.body.velocity = way * (1 / dt)
        self.from, self.to = self.to, self.from
        self.wait = self.rest
    end
end

return Platform
