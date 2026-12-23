-- Shows the coins that the player brought home.
local progress = require("scripts.progress")

local Home = {}

function Home:OnStart()
    for i = 1, progress.coins do
        local column = (i - 1) % 10
        local row = (i - 1) // 10
        local coin = Scene.createObject("Trophy", self.gameObject)
        coin.transform.position = Vec2(column * 0.8, -row * 0.9)
        coin:addComponent("SpriteRenderer")
        coin:addComponent("Animator", { clip = "res://animations/coin.anim" })
    end
end

return Home
