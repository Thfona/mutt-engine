-- A typical small script: it reads its own state, a component, and the time, and changes something now and then.
local Walker = {}

function Walker:OnStart()
    self.body = self:getComponent("Rigidbody")
    self.time = self.transform.position.x
end

function Walker:OnUpdate(dt)
    self.time = self.time + dt
    local position = self.transform.position
    if self.time > 1 then
        self.time = self.time - 1
        local direction = position:length() > 1 and -position:normalized() or Vec2(1, 0)
        self.body:applyImpulse(direction * 4)
    end
end

return Walker
