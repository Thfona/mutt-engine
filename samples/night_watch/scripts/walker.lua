-- Leads an animal along a path. The sheep and the wolves use it.
local Walker = {}
Walker.__index = Walker

-- `clips` are the paths of two animations: { idle = "...", move = "..." }.
function Walker.new(script, clips)
    local map = Scene.find("Map")
    local walker = setmetatable({
        script = script,
        transform = script.transform,
        sprite = script:getComponent("SpriteRenderer"),
        animator = script:getComponent("Animator"),
        grid = map:getComponent("NavGrid"),
        clips = clips,
    }, Walker)
    -- A path stays as it was when the bridge falls, so it may lead through the water now.
    map:subscribe(script, "NavChanged", function()
        if walker.path and not walker.grid:isPathClear(walker.path) then
            walker:goTo(walker.target)
        end
    end)
    return walker
end

-- Searches a path, and follows it as soon as it is there. Until then, the animal stays on the one before.
function Walker:goTo(target)
    self.target = target
    if self.request then
        self.request:cancel()
    end
    self.request = self.grid:findPath(self.transform.worldPosition, target, function(path)
        self.request = nil
        self.path = path
        -- The first point is the cell that the animal stands on.
        self.next = 2
    end, { nearest = true })
end

function Walker:stop()
    if self.request then
        self.request:cancel()
    end
    self.request, self.path = nil, nil
end

function Walker:isBusy()
    return self.request ~= nil or self.path ~= nil
end

-- Goes on along the path. Mud slows it down as it does the dog.
function Walker:update(speed, dt)
    local point = self.path and self.path.points[self.next]
    if not point then
        self.path = nil
        self.animator:play(self.clips.idle)
        return
    end
    local position = self.transform.worldPosition
    local step = speed / (self.grid:costAt(position) or 1) * dt
    local way = point - position
    if way:length() <= step then
        self.next = self.next + 1
        self.transform.position = point
    else
        self.transform.position = position + way:normalized() * step
    end
    if math.abs(way.x) > 0.05 then
        self.sprite.flipX = way.x < 0
    end
    self.animator:play(self.clips.move)
end

return Walker
