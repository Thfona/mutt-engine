# Saving

`Save.write` stores a table under a name, and `Save.read` returns it. This is `scripts/settings.lua`, which keeps the volume that the player has chosen:

```lua
local settings = nil

local module = {}

function module.get()
    if not settings then
        settings = Save.read("settings") or { music = 0.8 }
        Audio.setVolume("music", settings.music)
    end
    return settings
end

function module.save()
    Audio.setVolume("music", settings.music)
    local saved, reason = Save.write("settings", settings)
    if not saved then
        Log.warn("The settings were not saved: " .. reason)
    end
end

return module
```

Any script can use it:

```lua
local settings = require("scripts.settings")

local Louder = {}

function Louder:OnStart()
    local values = settings.get()
    values.music = math.min(values.music + 0.1, 1)
    settings.save()
end

return Louder
```

- A table can contain numbers, text, `true` and `false`, and other tables. Objects and functions cannot be saved, and are an error.
- The name of a save consists of letters, digits, `-`, and `_`. Do not use names that differ only in capital letters, such as `Slot` and `slot`. They are the same save on Windows, and two saves on Linux.
- If a save is damaged, for example because the power failed, the one before it is used.
- `Save.list()` returns all saves, the newest first, for games with several slots. `Save.delete` removes one.
- To save at the end, use `OnDestroy`. It also runs when the player closes the window, but not after a crash. It cannot keep the window open to ask the player first.

**After an update.** A new version of your game may need other data. Raise the **Save version** in the project settings when the content changes. `Save.read` returns the version of the save as a second value, so the script can tell which one it has:

```lua
local Slots = {}

function Slots:OnStart()
    Save.write("slot-1", { level = 2, bones = 5 })
    local data, info = Save.read("slot-1")
    if info.version < 1 then
        data.bones = 0
    end
    for _, save in ipairs(Save.list()) do
        Log.info(save.name .. " from " .. os.date("%Y-%m-%d", math.floor(save.time)))
    end
end

return Slots
```

Saves are in a folder of the player that is named after the **Identifier** of the project. Do not change it after you have published the game.
