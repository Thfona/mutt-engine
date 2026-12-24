-- Finds what a map says about its places: doors, exits, the pen. They are objects with a MapObject.
local places = {}

-- Everything below an object that has one of these kinds.
function places.below(object, kinds, found)
    found = found or {}
    for _, child in ipairs(object:getChildren()) do
        local place = child:getComponent("MapObject")
        if place and kinds[place.kind] then
            found[#found + 1] = place
        end
        places.below(child, kinds, found)
    end
    return found
end

function places.contains(place, position)
    local from = position - place.gameObject.transform.worldPosition
    return math.abs(from.x) <= place.size.x / 2 and math.abs(from.y) <= place.size.y / 2
end

function places.randomIn(place)
    local size = place.size
    return place.gameObject.transform.worldPosition + Vec2((math.random() - 0.5) * size.x, (math.random() - 0.5) * size.y)
end

return places
