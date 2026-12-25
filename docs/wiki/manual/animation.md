# Animation

## Clips

A clip shows pictures of a sheet one after another. Select the image in the Assets panel, click **+**, and choose **Animation clip**. The Animation panel shows its frames, where you can change their order and duration.

Add an **Animator** to an object to play a clip. Scripts can switch between clips. Playing the clip that already plays does not start it again, so this can be done in every frame:

```lua
local Dog = {}

Dog.requires = { "Animator" }

function Dog:OnCreate()
    self.animator = self:getComponent("Animator")
end

function Dog:OnUpdate()
    if Input.axis("move") ~= 0 then
        self.animator:play("res://animations/run.anim")
    else
        self.animator:play("res://animations/idle.anim")
    end
end

return Dog
```

## Events

A frame can have an event, such as `footstep`. Select the frame in the Animation panel, and type the name below it. The object then receives it:

```lua
local Steps = {}

Steps.requires = { "Animator" }

function Steps:OnCreate()
    self:getComponent("Animator"):play("res://animations/run.anim")
    self:subscribe("AnimationEvent", self.onEvent)
    self:subscribe("AnimationFinished", self.onFinished)
end

function Steps:onEvent(event)
    if event.name == "footstep" then
        Audio.playOnce("res://sounds/jump.wav", { volume = 0.2 })
    end
end

-- Only for clips that do not repeat.
function Steps:onFinished()
    self:getComponent("Animator"):play("res://animations/idle.anim")
end

return Steps
```

## States

A character with many clips is easier to handle with a file of states, which **+ > Animation states** creates. It has parameters, such as a speed, and transitions, such as from `idle` to `run` when the speed is greater than 0.1. The Animation panel edits all of them.

Choose the file as **States** of the Animator. The script then only reports what the character does, with `animator:set("speed", 3)`, `animator:set("grounded", true)`, and `animator:trigger("attack")`. Which clip follows is decided by the states.
