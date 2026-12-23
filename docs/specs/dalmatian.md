# Dalmatian: Rendering

| | |
|---|---|
| Target | `mutt_dalmatian` |
| First needed | M0 |
| Depends on | Basenji, Beagle, Newfoundland, Collie, Labrador, Corgi |
| Third-party | SDL3 for SDL_GPU and PNG loading, SDL_ttf from M2, with FreeType and HarfBuzz (all private) |

Dalmatian draws sprites, and everything else that ends up on screen.

## 1. Layers of the design

| Part | Job |
|---|---|
| Components | `SpriteRenderer`, `TextRenderer`, and `Camera`, set up by the game |
| Render list | Everything visible this frame, as plain data |
| `Renderer2D` | Sorts and batches the list |
| `GpuDevice` | Engine-owned interface over SDL_GPU |

`NullGpuDevice` accepts the same calls without a GPU, so tests can check the render list, draw order, and draw call count.

Four rules apply from M0, because the effects planned for M3 depend on them:

1. **An item in the render list is a run of one or more sprite instances** that share one place in the drawing order. Other modules can add items. A tilemap chunk is one item in M0, and a particle system can be one in M3.
2. **The sort key is built and compared in one place.** Vertical sorting adds a value between `order` and creation order.
3. **Drawing always goes to a given target**, which has its own size and pixel format, and never assumes the window. SDL_GPU fixes the target's format when a pipeline is created, so pipelines are looked up by shader, blend mode, and target format. Full-screen effects and lighting draw to a texture first.
4. **Shaders are created from data.** `GpuDevice` receives the compiled code for its platform and the number of samplers and uniform buffers, which SDL_GPU requires. SDL_shadercross can write these numbers as JSON. The engine's own shaders are embedded, but they take the same path that shaders from a game will take.

SDL_GPU runs on Direct3D 12 or Vulkan on Windows, and Vulkan on Linux. A command-line option can force a backend. If none works, the program reports it and exits.

The program creates the `GpuDevice` and passes it to the engine, because it owns the window. Drawing is collected in passes of plain data, each with a target, a view, instances, and draw calls. Modules that draw something in the world add a `RenderSource`, which fills the render list each frame. Modules that draw on top of it, such as the UI, add a system in the Render phase after Dalmatian's, and before the frame is finished at order 1000.

## 2. Textures and sprites

A `Texture` is loaded from a PNG using SDL (DEC-026). The default filter is `nearest`, which suits pixel art.

A sprite is an image and a pixel region. Components refer to these rather than to a texture on the GPU, so images can move into shared textures in M1 without changing any component. In M0, `sprite` refers to an image file, which acts as a sprite covering the whole image.

| `SpriteRenderer` property | Default |
|---|---|
| `sprite` | None: draws nothing |
| `region` | The whole sprite. Otherwise a `Rect` in image pixels, measured from the top left with Y down. Parts outside the image are not drawn, unless its `wrap` setting is `repeat` |
| `tint` | `#FFFFFFFF` |
| `flipX`, `flipY` | `false` |
| `pivot` | `[0.5, 0.5]`: the centre. `[0, 0]` is the bottom left |
| `layer` | `"default"` |
| `order` | `0` |

Size in world units is the region's size in pixels divided by `pixelsPerUnit`.

Samples stay half a pixel inside the region, so neighbouring parts of an image never show at its edges.

The `rendering` section of the project file has `pixelsPerUnit`, 32 by default, and `layers`, `["default"]` by default. A sprite with a layer that is not in the list is reported once and drawn in `default`, or in the first layer if there is none of that name.

## 3. Drawing order and batching

Items are sorted by:

1. Layer, in the order listed in the project file
2. `order` within the layer
3. Creation order of the component

The third rule keeps the result stable, so overlapping sprites never flicker.

After sorting, neighbours that share a texture, filter, blend mode, and shader become one draw call. Items are never moved to improve batching, so the visible order cannot change. Each sprite is one instance in a GPU buffer, and one shader draws them all. A second one, from M2, draws only the shape of an image in one colour. The UI lays it over buttons to highlight them.

Objects outside the camera's view are skipped.

Blending uses premultiplied alpha. Textures are converted when loaded, which avoids dark edges around transparent sprites.

Tinting, filtering, and blending use colour values as they are stored, in sRGB, without converting them to linear light (DEC-067). Textures and the window therefore use formats without automatic sRGB conversion, such as `R8G8B8A8_UNORM` and SDL_GPU's `SDR` window setting. This must be settled in M0, because changing it later would change how every transparent sprite looks.

## 4. Cameras

| `Camera` property | Default | Meaning |
|---|---|---|
| `height` | `10` | World units visible vertically. The width follows the window's shape |
| `background` | `#000000FF` | Clear colour |
| `priority` | `0` | The active camera with the highest value is used |
| `follow` | None | GameObject to follow |
| `followOffset` | `[0, 0]` | Offset from the target |

M0 draws one camera. With no camera, the screen is cleared and a warning is logged once.

Scripts use the `Screen` service for the camera in use:

| Function | Result |
|---|---|
| `camera()` | The camera in use, or empty |
| `size()` | Window size in pixels |
| `toWorld(point)` | World position of a screen position |
| `fromWorld(point)` | Screen position of a world position |

`toWorld` and `fromWorld` use the camera's position from the last drawn frame, which is what the player sees.

Following happens in step 5 and uses the target's blended pose, the same one that will be drawn in step 7 (DEC-031). In M0 the camera follows exactly. [M2](#74-m2-camera-controls) adds zoom, smoothing, and bounds.

## 5. Shaders

Engine shaders are written in HLSL and compiled during the build by SDL_shadercross:

| Format | Platform |
|---|---|
| DXIL | Direct3D 12 |
| SPIR-V | Vulkan |

Every build produces both formats and embeds them in the library. SDL_shadercross is a build tool and does not ship with games.

## 6. Performance

The target is 10,000 visible sprites at a 99th-percentile frame time under 8.3 ms on the reference machine.

| Budget on the reference machine | Time |
|---|---|
| Build and sort the render list | 2 ms |
| Batch and upload | 1 ms |
| GPU | 2 ms |
| Left for the rest of the frame | 3.3 ms |

These figures are starting estimates. Replace them with measurements once the benchmark exists.

## 7. Later milestones

- **Effects (M3).** Vertical sorting, particles, custom shaders, and point and ambient lights. The editor compiles user shaders on import. The four rules in §1 and the colour rule in §3 prepare for these. Lights multiply the stored colour values.

### 7.1 M1: Texture packing

Small images are copied into shared 2048 × 2048 textures, called pages, when they are loaded (DEC-040). Sprites using different images can then share a draw call. Nothing else changes, because components already refer to a texture and region.

An image is packed if all of these are true:

- It is at most 512 pixels wide and high.
- Its `wrap` setting is `clamp`.
- Its `pack` setting is on.

Images with different `filter` settings use separate pages. Each image has a 2-pixel border that repeats its edge, so neighbours never show through.

When an image is unloaded, its space is free again once the whole page is empty. After a scene change, pages that are less than half full are combined if that saves a page. A reloaded image of the same size is replaced in place, and otherwise gets a new space.

An image can therefore move to another place between frames. Code that keeps sprites it has made compares `Texture::place()` before it draws them again.

### 7.2 M1: Drawing for the editor

```cpp
class RenderingService {
    Result<void> draw(const View&, const RenderTarget&, std::optional<Color> background, float alpha);
    std::vector<Handle<GameObject>> drawnIn(const Rect& area, float alpha);          // front to back
    std::vector<std::vector<std::array<Vec2, 4>>> drawnShapes(std::span<const Handle<GameObject>>, float alpha);
    std::optional<Rect> drawnBounds(std::span<const Handle<GameObject>>, float alpha);
};
```

`draw` shows a world from any view in a texture, which Shepherd uses for its Scene and Game panels. `View` holds a position, height, and rotation, and does not need a `Camera` component. Without a background, it draws over what is there, such as the editor's grid. Each world has its own service.

The other functions help to select objects. `drawnIn` tests the drawn rectangles, turned and scaled, and a point is an area without a size.

### 7.3 M2: Text

`TextRenderer` draws text in the world. `UIText` in [Papillon](papillon.md#42-uitext) uses the same code.

| Property | Default | Meaning |
|---|---|---|
| `text` | `""` | UTF-8. `\n` starts a new line |
| `font` | The project's `defaultFont` | |
| `size` | `1` | Line height in world units |
| `color` | `#FFFFFFFF` | |
| `align` | `center` | `left`, `center`, or `right` |
| `wrapWidth` | `0` | World units. 0 means no wrapping |
| `pivot`, `layer`, `order` | As for sprites | |

SDL_ttf shapes the text and draws the glyphs (DEC-029). Dalmatian puts them into textures of its own and adds them to the render list as sprites. Text is therefore drawn in the same order as sprites, but as draw calls of its own, and tests can check it with the null device. SDL_ttf's own textures would need a pipeline beside the engine's.

The box of a text is as wide as `wrapWidth`, or its longest line without one, and as high as its lines. Lines are aligned inside this box, and `pivot` is a point of it. In the editor, a click anywhere in the box selects the text.

| Font import setting | Default | Meaning |
|---|---|---|
| `fallbacks` | None | Fonts to try, in order, for characters this font lacks |
| `pixelSize` | `0` | 0 draws sharp text at any scale. Any other font size always draws at that size and scales it, which pixel fonts need |
| `filter` | `linear` | `nearest` suits pixel fonts |

- `rendering.defaultFont` and `rendering.fallbackFonts` in the project file apply to every font, after its own fallbacks. The engine includes Anta, a small Latin font, as a last resort. It is the font of the editor too.
- A character that no font has is drawn as the box that the main font has for this, and logged once.
- Only the font's own `fallbacks` are used, and not those of its fallbacks. Two fonts cannot name each other, because assets cannot depend on each other in a circle.
- SDL_ttf needs fallback fonts to be open at the same size as the main one. Dalmatian opens each font with its fallbacks once per size in use, and closes sizes that have not been used for 10 seconds.
- Glyphs are drawn at the size they have on screen, rounded up to one of a fixed set of sizes: every pixel up to 32, then every 4 up to 64, 8 up to 128, 16 up to 256, and 32 up to 512, which is the largest. Zooming therefore does not create new glyphs every frame.
- Line breaks are chosen at one reference size and then kept. Hinting is off at every size, so widths stay in proportion.
- Lines are broken at spaces. A part without spaces that is too long, such as a sentence in Japanese, is broken at the last character that fits. Text wraps the same way in every window size.
- Text is laid out again only when its content, font, or width changes.
- Different fonts in one line share a baseline.
- Text that runs right to left is displayed correctly within a line, but the interface is not mirrored.

[Debug drawing](beagle.md#2-debug-drawing) gains text labels, using the engine's font at 16 pixels per line. Unlike `TextRenderer`, they keep this size at every zoom.

### 7.4 M2: Camera controls

| `Camera` property | Default | Meaning |
|---|---|---|
| `zoom` | `1` | 2 shows half the height. Must be above 0 |
| `bounds` | `[0, 0, 0, 0]` | World `Rect` that the view stays inside. No limit if its size is 0 |
| `smoothTime` | `0` | Seconds to cover about 63% of the distance to the target. 0 follows exactly |
| `deadZone` | `[0, 0]` | Size of the area in which the target moves without moving the camera |

- **Rotation** comes from the camera's object, so the view turns with it. Following changes the position only.
- **Smoothing** uses the exact solution for a target moving in a straight line during the frame, not a fixed fraction per frame. The path is therefore the same at every frame rate. The time is that of the target, so a camera stands still during a pause unless its target runs.
- **The dead zone** turns with the camera. The goal of the camera moves only as far as the target has left the area around it, and smoothing then applies to the goal.
- **Bounds** apply last, using the box that encloses the rotated view. If the view is larger than the bounds, it is zoomed in until it fits. If only one direction is too large, it still zooms in, so nothing outside is ever shown. They limit what is shown, not where the object of the camera is.
- `camera:snap()` jumps to the target. This also happens when a scene loads and when the target is teleported. A camera that gets another target moves there smoothly.

### 7.5 M2: Game resolution

The `rendering` section gains:

```json
"resolution": { "size": [1280, 720], "mode": "expand", "barColor": "#000000FF" }
```

| Mode | Behaviour |
|---|---|
| `expand` (default, DEC-053) | The whole reference area is always visible, and a differently shaped window shows more of the world. No bars |
| `letterbox` | Exactly the reference shape is shown, with bars at the sides or top |
| `integer` | The game is drawn at the reference size, then enlarged by the largest whole number that fits, with bars around it. For pixel art |

- `Camera.height` refers to the reference shape. In `expand` mode, a narrower window shows more height, and a wider one shows more width.
- Without a `resolution` entry, cameras work as they did in M0.
- In `integer` mode, one image pixel must be one reference pixel, or pixels would differ in size. The camera's height is therefore set to the reference height divided by `pixelsPerUnit`, its own `height` is ignored, and `zoom` is rounded to a whole number (DEC-054). The edges of the view are rounded to whole pixels when drawing, unless the camera is turned by something else than right angles. The UI is drawn in the same low resolution.
- If the window is smaller than the reference size in `integer` mode, the picture is reduced to fit, and a warning is logged once.
- In `letterbox` mode, everything is drawn straight into its part of the window. In `integer` mode, it is drawn into a small texture first. Modules that draw after the world get the place of the picture from `RenderingService::picture()`.
- `Screen.area()` returns the part of the window inside the bars. `toWorld` and `fromWorld` take bars and scaling into account. A pointer over a bar gives a position outside the view.

### 7.6 M2: Uploading large images

Images loaded in the background are sent to the GPU in strips of at most 8 MB per frame, so a large texture does not cause a slow frame. The texture is ready once the last strip has arrived. The limit is for all images together. If a texture is needed before that, the rest is sent at once.

## 8. Tests

- Reference images cover region, tint, transparency, flipping, layers, and a rotated and scaled child. At most 0.1% of pixels may differ by more than 2 out of 255 in any channel.
- 10,000 sprites with one texture use fewer than 10 draw calls.
- Mixed textures draw in the right order, checked with the null device.
- An item with many instances keeps its place between two single sprites.
- White at 50% alpha over black gives a grey of 128 out of 255, within 1.
- The same scene drawn to two targets with different sizes and pixel formats is correct in both.
- Moving the camera does not change world positions.
- A followed object moving at constant speed stays still on screen at 144 FPS.
- The benchmark scene meets the frame time target.
- In M2: text renders at several sizes with the right alignment and line breaks. A string mixing Latin, Cyrillic, and Japanese uses the fallback fonts.
- In M2: smoothing follows the same path at 30, 60, and 144 FPS. The view stays inside its bounds at every zoom and rotation.
- In M2: each resolution mode is correct at 16:9, 16:10, and 21:9. In `integer` mode, every source pixel covers the same number of screen pixels.
- In M1: 10,000 overlapping sprites using 64 small images in mixed order use fewer than 10 draw calls, and look the same as without packing.

## 9. Requirements owned

| Requirement | Where |
|---|---|
| REN-001 | §1, §8 |
| REN-002 | §2 |
| REN-003 | §2 |
| REN-004 | §2 |
| REN-005 | §3 |
| REN-006 | §4 |
| REN-007 | §4 |
| REN-008 | §4, §7.4 |
| REN-012 | §7 |
| REN-013 | §7.3 |
| REN-023 | §7 |
| REN-024 | §7 |
| REN-027 | §1 |
| REN-028 | §5 |
| REN-029 | §7 |
| REN-030 | §3 |
| REN-031 | §7.5 |
| REN-032 | §7 |
| REN-033 | §7.4 |
| REN-034 | §7.3 |
| REN-035 | §2, §7.1 |
| NFR-003 | §6 |
