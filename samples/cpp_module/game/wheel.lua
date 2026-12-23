-- A component written in C++ is used like any other.
local Wheel = {}

function Wheel:OnStart()
    self.spinner = self:getComponent("Spinner")
    self:subscribe("SpinnerTurned", self.onTurned)
end

function Wheel:onTurned(event)
    assert(event.spinner == self.gameObject and event.turns == self.spinner.turns)
    print("full turns: " .. event.turns)
    if event.turns == 3 then
        self.spinner:reverse()
        assert(self.spinner.speed == -720)
        Game.quit()
    end
end

return Wheel
