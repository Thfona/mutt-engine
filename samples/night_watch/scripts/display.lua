-- Shows the name, the health, the sheep, and messages.
local game = require("scripts.game")

local Display = {}

local FULL, EMPTY = Color(0.88, 0.28, 0.29, 1), Color(0.2, 0.22, 0.32, 1)

function Display:OnCreate()
    self.home = self.gameObject:findChild("Home"):getComponent("LocalizedText")
    self.behind = self.gameObject:findChild("Behind")
    self.message = self.gameObject:findChild("Message")
    self.message.active = false
    self.shade = self.gameObject:findChild("Shade")
    World.subscribe(self, "StatusChanged", self.onChange)
    World.subscribe(self, "Message", self.onMessage)
    self:onChange() -- the texts need their values before they are seen
end

function Display:OnStart()
    self.gameObject:findChild("Name"):getComponent("UIText").text = game.name()
    -- The scene appears out of the dark.
    self:start(function()
        local image = self.shade:getComponent("UIImage")
        for i = 20, 0, -1 do
            image.tint = Color(0, 0, 0, i / 20)
            Wait.seconds(0.02)
        end
        self.shade.active = false
    end)
end

function Display:onChange()
    for i = 1, game.maxHealth do
        local heart = self.gameObject:findChild("Heart " .. i):getComponent("UIImage")
        heart.tint = i <= game.health and FULL or EMPTY
    end
    self.home:setValues({ count = game.countHome(), total = game.sheep })
    self.behind.active = #game.following > 0
    self.behind:getComponent("LocalizedText"):setValues({ count = #game.following })
end

function Display:onMessage(event)
    local text = self.message:getComponent("LocalizedText")
    text.key = event.key
    text:setValues(event.values)
    self.message.active = true
    if self.hiding then
        self.hiding:cancel()
    end
    self.hiding = self:after(5, function()
        self.message.active = false
    end)
end

return Display
