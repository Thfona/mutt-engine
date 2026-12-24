# Menus and displays

The UI is made of objects as well. An object with a **Canvas** contains the elements, and each of them has a **UI Rect** that says where it is.

| Component | Shows |
|---|---|
| UI Image | A picture or a plain rectangle |
| UI Text | Text |
| UI Button | Nothing itself. It makes the UI Image of its object react |
| UI Text Field | One line that the player can type into |
| UI Stack | Nothing itself. It arranges the elements inside it in a row or a column |

Choose the canvas in the Hierarchy to edit it in the Scene view, separately from the world.

## Where elements are

An element is placed from a side of its parent. With `horizontal` as `right`, `vertical` as `top`, and an `offset` of 20 and 10, it is 20 units from the right edge and 10 from the top, on every screen. `stretch` makes it as large as its parent, apart from its `margins`.

The layout is made for the **Reference Size** of the canvas, and scaled to the real window.

## Buttons

This script belongs to a canvas with two buttons, called `Play` and `Quit`:

```lua
local Menu = {}

Menu.requires = { "Canvas" }

function Menu:OnCreate()
    self.gameObject:findChild("Play"):subscribe(self, "Clicked", self.onPlay)
    self.gameObject:findChild("Quit"):subscribe(self, "Clicked", self.onQuit)
    self:subscribe("Cancelled", self.onQuit) -- Escape, or the right button of a gamepad
end

function Menu:OnStart()
    UI.focus(self.gameObject:findChild("Play"))
end

function Menu:onPlay()
    Audio.playOnce("res://sounds/click.wav", { group = "ui" })
    self.gameObject.active = false
end

function Menu:onQuit()
    Game.quit()
end

return Menu
```

Buttons work with the mouse, the keyboard, and a gamepad. The arrow keys go to the next button in that direction. Choose **First Focus** of the canvas, so that players without a mouse have a place to start.

**Modal.** A modal canvas keeps all input from the game, as a menu should. A display such as a health bar is not modal.

**Pause menus** also need **Run while paused**, or they stop together with the game.

## Displays

`fill` draws only a part of an image. This script shows a health bar and a number, in elements called `Bar` and `Label`:

```lua
local Display = {}

Display.requires = { "Canvas" }

function Display:OnCreate()
    self.bar = self.gameObject:findChild("Bar"):getComponent("UIImage")
    self.label = self.gameObject:findChild("Label"):getComponent("UIText")
    self:show(3, 5)
end

function Display:show(health, most)
    self.bar.fill = health / most
    self.label.text = health .. " / " .. most
end

return Display
```

## Text fields

A **UI Text Field** asks the player for a word, such as a name. Put it on an object together with a UI Image for the background and a UI Text, which says how the text looks. The player clicks it, or chooses it with the arrow keys and presses Enter. Enter ends typing, and Escape brings the old text back.

This script belongs to the object of a text field:

```lua
local NameField = {}

NameField.requires = { "UITextField" }

function NameField:OnCreate()
    self.field = self.gameObject:getComponent("UITextField")
    self.field.placeholder = "Name of the dog"
    self.field.maxLength = 12
    self:subscribe("TextSubmitted", self.onSubmitted)
end

function NameField:onSubmitted(event)
    if event.field.text == "" then
        event.field.text = "Rex"
    end
    Log.info("Hello, " .. event.field.text)
end

return NameField
```

**TextChanged** is sent for each letter, for example to turn on a button once there is a name. While the player types, no key reaches the game. Languages such as Japanese are typed with the input method of the system, which works without any setup. The game then needs a [font](sprites.md) that has these characters, under **Fallback fonts** in the project settings.

## Sliders

There is no slider yet. A volume setting can use two buttons and an image with `fill`, as in the options of `samples/good_boy`.
