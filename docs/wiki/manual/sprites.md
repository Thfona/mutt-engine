# Sprites, cameras, and text

Positions are in world units, with X to the right and Y up. With the default of 32 pixels per unit, an image of 32 pixels is one unit wide. Change **Pixels Per Unit** in the project settings.

## Sprites

Drag an image into the Scene view, or add a **Sprite Renderer** to an object. A sheet with several pictures is used with `region`, which selects a part in pixels from the top left.

What is drawn on top is decided by the layer first, and then by `order`. Layers belong to the project settings.

```lua
local Hurt = {}

Hurt.requires = { "SpriteRenderer" }

function Hurt:OnCreate()
    self.sprite = self:getComponent("SpriteRenderer")
    self.sprite.sprite = "res://art/dog.png"
    self.sprite.region = Rect(0, 0, 32, 32)
    self.sprite.order = 5
    self.sprite.flipX = true
end

function Hurt:OnUpdate(dt)
    local tint = self.sprite.tint
    -- Fades out. The last number is the opacity.
    self.sprite.tint = Color(tint.r, tint.g, tint.b, math.max(tint.a - dt * 0.5, 0))
end

return Hurt
```

For pixel art, choose **nearest** as the filter in the import settings of an image, so that it stays sharp.

Mutt has no mipmaps, which are smaller copies of an image. A large image that is drawn much smaller can flicker while it moves, so make the image about as large as it is on the screen.

## A view from above

In a game that is seen from above, whatever is lower on the screen is nearer. Turn on **Sort by height** for a layer in the project settings, on the page **Rendering**. In this layer, `order` still comes first, and then the height decides.

- A tall sprite is sorted by its position, which is often its middle. Set **Sort Offset** so that it leads from there to the foot, such as `(0, -1)` for a tree that is two units high.
- A figure made of several sprites needs a **Sort Group** on the object around them. Otherwise, somebody could step between a head and its hat.
- Each row of a tilemap is sorted on its own, so characters walk between trees that are made of tiles.

## Cameras

A scene needs an object with a **Camera**. `height` is how much of the world it shows from bottom to top.

| Property | Use it to |
|---|---|
| `follow`, `followOffset` | Follow an object |
| `smoothTime` | Follow more softly |
| `deadZone` | Let the object move a little before the camera does |
| `bounds` | Stay inside the level |
| `zoom` | Show a smaller part, larger |

```lua
local Zoomer = {}

function Zoomer:OnStart()
    self.camera = Screen.camera()
end

function Zoomer:OnUpdate(dt)
    -- Comes closer until everything is twice as large.
    self.camera.zoom = math.min(self.camera.zoom + dt * 0.5, 2)
end

return Zoomer
```

`Screen.toWorld(Input.mousePosition())` tells which place in the world the pointer is on.

**Other screens.** The **Resolution** page of the project settings has a size that the game is designed for. `expand` shows more of the world on wide screens, `letterbox` adds bars, and `integer` is for pixel art that must not be stretched unevenly.

## Text

**Text Renderer** draws text in the world, such as a name above a character. For menus and displays, use [UI text](ui.md) instead, which stays in its place on the screen.

```lua
local Damage = {}

Damage.requires = { "TextRenderer" }

function Damage:OnCreate()
    local text = self:getComponent("TextRenderer")
    text.text = "-1"
    text.size = 0.6
    text.color = Color("#D6403AFF")
    text.layer = "foreground"
    self:after(1, function()
        self.gameObject:destroy()
    end)
end

function Damage:OnUpdate(dt)
    self.transform.position = self.transform.position + Vec2(0, dt)
end

return Damage
```

Import a `.ttf` or `.otf` file to use another font. The default for the whole project is on the page **Rendering**.
