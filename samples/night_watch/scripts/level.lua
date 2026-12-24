-- The farm or the forest: puts the dog and the sheep in their places, and watches where the dog goes.
local game = require("scripts.game")
local herd = require("scripts.herd")
local places = require("scripts.places")

local Level = {}

Level.properties = {
    { "map", Property.object() },
    { "dog", Property.object() },
    { "pauseMenu", Property.object() },
    { "music", Property.asset("AudioClip") },
}

local KINDS = { entry = true, exit = true, door = true, pen = true, bridge = true }

function Level:OnCreate()
    math.randomseed(1) -- the same night for everybody
    game.settings()
    Window.setCursor("hidden") -- until a menu needs it
    Audio.playMusic(self.music, { fade = 2 })
    self.dogScript = self.dog:getScript("res://scripts/dog.lua")
    herd.start(self.dogScript)
    self.places = places.below(self.map, KINDS)
    self.pen = self:place("Pen")
    self.bridge = self:place("Bridge area")
    if self.bridge and not game.progress().bridge then
        self:breakBridge()
    end
    self:arrive(game.entry)
    self:addSheep()
end

function Level:OnStart()
    self.outside = Screen.camera().bounds
    Screen.camera():snap()
    game.changed()
    if game.message then
        game.say(game.message)
        game.message = nil
    end
end

function Level:place(name)
    for _, place in ipairs(self.places) do
        if place.gameObject.name == name then
            return place
        end
    end
end

function Level:arrive(name)
    local entry = self:place(name)
    for _, place in ipairs(self.places) do
        -- Any other one if the scene was started by itself in the editor.
        entry = entry or place.kind == "entry" and place or nil
    end
    self.dog.transform:teleport(entry.gameObject.transform.worldPosition)
end

-- The sheep that came along, and those that are home already.
function Level:addSheep()
    local position = self.dog.transform.worldPosition
    for _, number in ipairs(game.following) do
        local sheep = Scene.instantiate("res://prefabs/sheep.prefab", { position = position })
        local script = sheep:getScript("res://scripts/sheep.lua")
        script.number, script.state = number, "following"
        herd.add(script)
    end
    for number = 1, self.pen and game.sheep or 0 do
        if game.progress().home[number] then
            local sheep = Scene.instantiate("res://prefabs/sheep.prefab", { position = places.randomIn(self.pen) })
            local script = sheep:getScript("res://scripts/sheep.lua")
            script.number = number
            script:stayIn(self.pen)
        end
    end
end

function Level:OnUpdate()
    if Input.wasPressed("pause") then
        self.pauseMenu.active = true
        return
    end
    if self.finished then
        return
    end
    local position = self.dog.transform.worldPosition
    if self.pen and places.contains(self.pen, position) then
        herd.bringHome(self.pen)
        if game.countHome() == game.sheep then
            self.finished = true
            self:after(4, game.finish)
        end
    end
    if self.bridge then
        self:watchBridge(position)
    end
    self:watchExits(position)
end

function Level:watchExits(position)
    local inside = nil
    for _, place in ipairs(self.places) do
        if (place.kind == "exit" or place.kind == "door") and places.contains(place, position) then
            inside = place
        end
    end
    -- Only once for each time that the dog goes there.
    if inside == self.at then
        return
    end
    self.at = inside
    if not inside then
        return
    end
    if inside.kind == "door" then
        self:enterHouse(inside)
    elseif not inside:get("scene") then
        self:leaveHouse(inside)
    elseif not game.progress().lantern then
        game.say("hint.dark")
    else
        game.entry = inside:get("entry")
        Scene.load(inside:get("scene"))
    end
end

-- The house is a scene of its own beside the farm, so the farm stays as it is meanwhile.
function Level:enterHouse(door)
    if self.house then
        return
    end
    Audio.playOnce("res://sounds/door.wav")
    self.house = Scene.load(door:get("scene"), { add = true })
    self:start(function()
        local house = self.house
        Wait.condition(function()
            return house:isLoaded() or house.error ~= nil
        end)
        if house.error then
            return
        end
        self.placesOutside = self.places
        self.places = places.below(house:roots()[1], KINDS)
        self:arrive(door:get("entry"))
        local camera = Screen.camera()
        camera.bounds = Rect(100, 0, 20, 12)
        camera:snap()
    end)
end

function Level:leaveHouse(exit)
    local entry = exit:get("entry")
    Audio.playOnce("res://sounds/door.wav")
    self.places, self.placesOutside = self.placesOutside, nil
    self.house:unload()
    self.house = nil
    self:arrive(entry)
    local camera = Screen.camera()
    camera.bounds = self.outside
    camera:snap()
end

-- The bridge holds until the dog has crossed it for the first time.
function Level:watchBridge(position)
    if not game.progress().bridge then
        return
    end
    local from = position - self.bridge.gameObject.transform.worldPosition
    local half = self.bridge.size.x / 2
    if math.abs(from.x) < half and math.abs(from.y) < 1.5 then
        self.crossing = true
    elseif self.crossing and math.abs(from.x) > half + 1.2 then
        self.crossing = false
        for _, sheep in ipairs(herd.sheep) do
            if places.contains(self.bridge, sheep.transform.worldPosition) then
                self.crossing = true -- not while a sheep is on it
                return
            end
        end
        self:breakBridge()
        game.progress().bridge = false
        game.save()
        Audio.playOnce("res://sounds/bridge.wav")
        game.say("bridge")
    end
end

-- Water is solid, so the paths of all animals change with it.
function Level:breakBridge()
    local planks = self.map:findChild("Bridge"):getComponent("Tilemap")
    local water = self.map:findChild("Water"):getComponent("Tilemap")
    local middle, size = self.bridge.gameObject.transform.worldPosition, self.bridge.size
    local left, bottom = planks:worldToCell(middle - size * 0.5 + Vec2(0.5, 0.5))
    for x = left, left + size.x - 1 do
        for y = bottom, bottom + size.y - 1 do
            planks:setTile(x, y, -1)
            water:setTile(x, y, 8)
        end
    end
end

return Level
