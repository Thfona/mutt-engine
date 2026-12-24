-- What every menu does with its buttons.
local buttons = {}

-- Calls action(self) when the button with this name below the object is pressed.
function buttons.connect(self, name, action)
    local button = self.gameObject:findChild(name)
    button:subscribe(self, "Clicked", function(menu)
        Audio.playOnce("res://sounds/click.wav", { group = "ui" })
        action(menu)
    end)
    button:subscribe(self, "Focused", function()
        Audio.playOnce("res://sounds/focus.wav", { group = "ui", volume = 0.5 })
    end)
    return button
end

return buttons
