# Dalmatian: rendering

Dalmatian draws the game: sprites, texts, particles, light, and effects, seen through cameras. It uses SDL_GPU, which means Direct3D 12 or Vulkan.

## What is in it

| Header | Contents |
|---|---|
| `sprite_renderer.h`, `text_renderer.h`, `particle_emitter.h`, `lights.h`, `camera.h`, `sort_group.h` | The components |
| `texture.h`, `font.h`, `shader.h`, `material.h` | The assets |
| `screen_service.h` | `Screen` in Lua |
| `rendering_service.h`, `render_list.h` | Where other modules add what they want to be drawn |
| `gpu_device.h`, `renderer2d.h` | The device, and drawing with it. There is a device for tests that draws nothing |
| `resolution.h`, `view.h` | How the picture fits into the window |

The folder `shaders` has the engine's own shaders, which are compiled when the engine is built. `resources` has the built-in font.

## How to use it

Most games use the components in the editor or in Lua. A C++ component can change them:

```cpp
void fadeOut(corgi::GameObject& object, float alpha) {
    if (auto* sprite = object.getComponent<dalmatian::SpriteRenderer>()) {
        Color tint = sprite->tint();
        tint.a = alpha;
        sprite->setTint(tint);
    }
}
```

## More

- [Specification](../../docs/specs/dalmatian.md): all details, and the reasons behind them
- [Sprites, cameras, and text](https://thfona.github.io/mutt-engine/manual/sprites/), in the wiki
- [Particles and light](https://thfona.github.io/mutt-engine/manual/particles/), in the wiki
- [Shaders and effects](https://thfona.github.io/mutt-engine/manual/shaders/), in the wiki
