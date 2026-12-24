-- Shows what somebody says, one text after another. The game waits meanwhile.
local buttons = require("scripts.buttons")

local Talk = {}

function Talk:OnCreate()
    buttons.connect(self, "Next", self.next)
    self:subscribe("Cancelled", self.next)
end

-- `keys` are the texts. `done` is called after the last one.
function Talk:say(keys, values, done)
    self.keys, self.values, self.done, self.at = keys, values, done, 1
    self.gameObject.active = true
    self:show()
end

function Talk:show()
    local words = self.gameObject:findChild("Words"):getComponent("LocalizedText")
    words.key = self.keys[self.at]
    words:setValues(self.values)
end

function Talk:next()
    self.at = self.at + 1
    if self.at <= #self.keys then
        self:show()
        return
    end
    self.gameObject.active = false
    if self.done then
        self.done()
    end
end

function Talk:OnEnable()
    Time.setPaused(true)
    Window.setCursor("visible")
end

function Talk:OnDisable()
    Time.setPaused(false)
    Window.setCursor("hidden")
end

return Talk
