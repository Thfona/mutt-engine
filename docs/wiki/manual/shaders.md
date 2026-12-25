# Shaders and effects

A shader decides the colour of each pixel of an image. With one of your own, a character flashes white when it is hit, water moves in waves, or the whole picture turns grey when the game is over.

Shaders are written in HLSL, in any text editor. If that is new to you, start with the example below and change a little at a time. The game shows your changes as soon as you save.

## A first shader

1. Click **+** in the Assets panel, and choose **Shader for sprites**. The new file already works.
2. Select it, click **+** again, and choose **Material**. A material uses a shader and gives it its values.
3. Drag the material to the **Material** property of a Sprite Renderer. Tilemaps, Text Renderers, and UI images have this property too.
4. Select the material. The Inspector shows every value of the shader. Set **Amount** to 1, and the sprite has one colour.

This is `shaders/flash.hlsl`:

```hlsl
#include "mutt/sprite.hlsli"

float4 color;
float amount;

float4 shade(Sprite sprite) {
    float4 image = sampleSprite(sprite.uv) * sprite.tint;
    return lerp(image, color * image.a, amount);
}
```

The first line brings in what the engine offers. Then come the values that a material can set. The engine calls `shade` for each pixel, and draws the colour that it returns.

This is `shaders/flash.material`:

```json
{
  "format": "mutt.material", "version": 1,
  "shader": { "path": "res://shaders/flash.hlsl" },
  "values": { "color": "#FFFFFFFF" }
}
```

You never need to write such a file yourself, because the Inspector does it.

## What a shader can use

| For sprites | Meaning |
|---|---|
| `sampleSprite(uv)` | The colour of the image at a place |
| `sprite.uv` | The place of this pixel, for `sampleSprite` |
| `sprite.localUv` | The same from 0 to 1, from the top left to the bottom right of the drawn part |
| `sprite.texel` | The size of one pixel of the image, to look at its neighbours |
| `sprite.tint` | The tint of the sprite |
| `time` | The time of the game in seconds. It stops while the game is paused |

- **Values** have the types `float`, `float2`, `float3`, or `float4`. One with `color` in its name gets a colour picker. Up to 64 numbers are possible.
- **Other images.** `Texture2D noise;` adds an image that the material chooses. Read it with `sampleTexture(noise, uv)`, where `uv` goes from 0 to 1. Up to four are possible.
- **Transparency.** Colours are already multiplied by their opacity, so a pixel that is half visible and white is `float4(0.5, 0.5, 0.5, 0.5)`. This is why the example uses `color * image.a`.
- **Glow.** Set **Blend** to **add** in the material, and the sprite adds its light to what is behind it.
- **Shared code** goes into a `.hlsli` file, which shaders include with `#include "common.hlsli"`.

## Changing values while the game runs

`setValue` changes a value for one object. All others with the same material stay as they are.

```lua
local Hurt = {}

Hurt.requires = { "SpriteRenderer" }

function Hurt:OnStart()
    self.sprite = self:getComponent("SpriteRenderer")
    self.sprite.material = "res://shaders/flash.material"
    self:flash()
end

-- Other scripts can call this as well.
function Hurt:flash()
    self:start(function()
        for i = 10, 0, -1 do
            self.sprite:setValue("amount", i / 10)
            Wait.seconds(0.02)
        end
        -- Back to the values of the material.
        self.sprite:clearValues()
    end)
end

return Hurt
```

## Effects for the whole picture

A **Shader for full-screen effects** changes the finished picture of the world. Add its material to the **Effects** of the camera. Several effects are applied from top to bottom. Menus and displays are drawn afterwards, so they stay readable.

This is `shaders/grey.hlsl`:

```hlsl
#include "mutt/screen.hlsli"

float amount;

float4 shade(float2 uv) {
    float4 color = sampleScreen(uv);
    float grey = dot(color.rgb, float3(0.3, 0.6, 0.1));
    return lerp(color, float4(grey.xxx, color.a), amount);
}
```

This is `shaders/grey.material`:

```json
{
  "format": "mutt.material", "version": 1,
  "shader": { "path": "res://shaders/grey.hlsl" },
  "values": { "amount": 1 }
}
```

```lua
local GameOver = {}

function GameOver:OnStart()
    Screen.camera().effects = { "res://shaders/grey.material" }
end

function GameOver:OnDestroy()
    Screen.camera().effects = {}
end

return GameOver
```

`sampleScreen(uv)` reads the picture, and `screenSize` is its size in pixels. The Game panel shows effects, and the Scene view does not.

## When something is wrong

- A mistake in a shader appears in the **Log** with its file and line. Click it to open the file there, if you have set a command for scripts in the preferences.
- While a shader has a mistake, the game goes on with the last version that worked. If there is none, whatever uses it is drawn in magenta.
- An [exported game](exporting.md) contains your shaders in a finished form. A mistake stops the export.
