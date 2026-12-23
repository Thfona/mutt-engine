# Dalmatian: Rendering

| | |
|---|---|
| Target | `mutt_dalmatian` |
| First needed | M0 |
| Depends on | Basenji, Beagle, Newfoundland, Collie, Labrador, Corgi |
| Third-party | SDL3 for SDL_GPU and PNG loading, SDL_ttf from M2 (private) |

Dalmatian draws sprites, and everything else that ends up on screen.

## 1. Layers of the design

| Part | Job |
|---|---|
| Components | `SpriteRenderer` and `Camera`, set up by the game |
| Render list | Everything visible this frame, as plain data |
| `Renderer2D` | Sorts and batches the list |
| `GpuDevice` | Engine-owned interface over SDL_GPU |

`NullGpuDevice` accepts the same calls without a GPU, so tests can check the render list, draw order, and draw call count.

SDL_GPU runs on Direct3D 12 or Vulkan on Windows, Vulkan on Linux, and Metal on macOS. A command-line option can force a backend. If none works, the program reports it and exits.

## 2. Textures and sprites

A `Texture` is loaded from a PNG using SDL (DEC-026). The default filter is `nearest`, which suits pixel art.

A `Sprite` is a texture and a pixel region. Components refer to sprites rather than whole textures, so images can move into shared textures in M1 without changing any component. An image used directly acts as a sprite covering the whole texture.

| `SpriteRenderer` property | Default |
|---|---|
| `sprite` | None: draws nothing |
| `region` | The whole sprite |
| `tint` | `#FFFFFFFF` |
| `flipX`, `flipY` | `false` |
| `pivot` | `[0.5, 0.5]`: the centre. `[0, 0]` is the bottom left |
| `layer` | `"default"` |
| `order` | `0` |

Size in world units is the region's size in pixels divided by `pixelsPerUnit`.

## 3. Drawing order and batching

Items are sorted by:

1. Layer, in the order listed in the project file
2. `order` within the layer
3. Creation order of the component

The third rule keeps the result stable, so overlapping sprites never flicker.

After sorting, neighbours that share a texture, filter, blend mode, and shader become one draw call. Items are never moved to improve batching, so the visible order cannot change. Each sprite is one instance in a GPU buffer, and one shader draws them all.

Objects outside the camera's view are skipped.

Blending uses premultiplied alpha. Textures are converted when loaded, which avoids dark edges around transparent sprites.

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

Following happens in step 5 and uses the target's blended pose, the same one that will be drawn in step 7 (DEC-031). In M0 the camera follows exactly.

## 5. Shaders

Engine shaders are written in HLSL and compiled during the build by SDL_shadercross:

| Format | Platform |
|---|---|
| DXIL | Direct3D 12 |
| SPIR-V | Vulkan |
| MSL | Metal |

Every build produces all three formats and embeds them in the library. SDL_shadercross is a build tool and does not ship with games. MSL output is compiled on macOS CI from M0 but first drawn with in M2.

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

- **Text (M2).** SDL_ttf shapes UTF-8 text and supplies fallback fonts (DEC-029). Glyphs go through the normal batches.
- **Camera controls and resolution (M2).** Zoom, rotation, bounds, and smoothing that does not depend on frame rate. The game draws at a reference resolution, then fits the window by letterbox, expand, or integer scaling.
- **Effects (M3).** Vertical sorting, particles, custom shaders, and point and ambient lights. The editor compiles user shaders on import.
- **Later.** Camera shake, shadows, normal maps, and post-processing chains.

### 7.1 M1: Texture packing

Small images are copied into shared 2048 × 2048 textures, called pages, when they are loaded (DEC-040). Sprites using different images can then share a draw call. Nothing else changes, because components already refer to a texture and region.

An image is packed if all of these are true:

- It is at most 512 pixels wide and high.
- Its `wrap` setting is `clamp`.
- Its `pack` setting is on.

Images with different `filter` settings use separate pages. Each image has a 2-pixel border that repeats its edge, so neighbours never show through.

When an image is unloaded, its space is free again once the whole page is empty. Pages that are less than half full are repacked after a scene change. A reloaded image of the same size is replaced in place, and otherwise gets a new space.

### 7.2 M1: Drawing for the editor

```cpp
void drawWorld(World&, const View&, RenderTarget&);
```

This draws a world from any view into a texture, which Shepherd uses for its Scene and Game panels. `View` holds a position, height, and rotation, and does not need a `Camera` component. The renderer also reports what was drawn at a given point, front to back, for selecting objects.

## 8. Tests

- Reference images cover region, tint, transparency, flipping, layers, and a rotated and scaled child. At most 0.1% of pixels may differ by more than 2 out of 255 in any channel.
- 10,000 sprites with one texture use fewer than 10 draw calls.
- Mixed textures draw in the right order, checked with the null device.
- Moving the camera does not change world positions.
- A followed object moving at constant speed stays still on screen at 144 FPS.
- The benchmark scene meets the frame time target.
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
| REN-008 | §7 |
| REN-009 | §7 |
| REN-012 | §7 |
| REN-013 | §7 |
| REN-023 | §7 |
| REN-024 | §7 |
| REN-025 | §7 |
| REN-026 | §7 |
| REN-027 | §1 |
| REN-028 | §5 |
| REN-029 | §7 |
| REN-030 | §3 |
| REN-031 | §7 |
| REN-032 | §7 |
| REN-033 | §7 |
| REN-034 | §7 |
| REN-035 | §2, §7.1 |
| NFR-003 | §6 |
