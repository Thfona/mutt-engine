# Audio

Mutt plays `.wav` and `.ogg` files. Use WAV for short effects and Ogg Vorbis for music.

| To play | Use |
|---|---|
| A sound of an object, such as an engine that repeats | An **Audio Source** |
| A short sound that must be heard to its end, also if its object disappears | `Audio.playOnce` |
| Music | `Audio.playMusic` |

```lua
local Radio = {}

Radio.requires = { "AudioSource" }

function Radio:OnCreate()
    self.source = self:getComponent("AudioSource")
    self.source.clip = "res://sounds/home.wav"
    self.source.loop = true
end

function Radio:OnStart()
    -- One track fades into the other. It goes on when the scene changes.
    Audio.playMusic("res://music/walk.ogg", { fade = 1.5 })
    self.source:play({ fade = 0.5 })
    self:after(1, function()
        self.source:fadeTo(0.2, 0.5)
    end)
    self:after(2, function()
        self.source:stop({ fade = 0.5 })
    end)
end

return Radio
```

Small changes of the pitch make a sound that is heard often less tiring:

```lua
local Collector = {}

function Collector:OnStart()
    for _ = 1, 3 do
        Audio.playOnce("res://sounds/bone.wav", { pitch = 0.9 + math.random() * 0.2, volume = 0.7 })
    end
end

return Collector
```

## Volume

Every sound belongs to a group: `effects`, `music`, or `ui`. The page **Audio** of the project settings changes them and adds others. `Audio.setVolume("music", 0.5)` changes the volume of a group while the game runs, and `master` is the group of everything. The engine does not remember what players choose, so [save](saving.md) it.

Sounds pause together with the game, except in groups that are set to play on. Those are `music` and `ui` at first.

**Limits.** At most 64 sounds play at the same time. If there are more, those with the lowest `priority` stop first.
