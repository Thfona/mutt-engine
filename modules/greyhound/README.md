# Greyhound: game loop

Greyhound makes the game run. It decides what happens in a frame and in which order, and it measures and stops time. The player, the editor, and the tests all use this one loop.

## What is in it

| Header | Contents |
|---|---|
| `game_loop.h` | `GameLoop`, which runs one frame of a world |
| `time_service.h` | `Time` and `Game` in Lua: slow motion, pausing, quitting |
| `window_service.h` | `Window` in Lua: fullscreen, the cursor, vertical sync, the frame limit |
| `frame_limiter.h` | Waits when a game runs faster than its limit |

## How to use it

```cpp
void play(greyhound::GameLoop& loop, corgi::World& world, int frames) {
    for (int i = 0; i < frames; ++i) {
        loop.update(world, 1.0 / 60.0);
        loop.draw(world);
    }
}
```

A test passes the time itself, so it has the same result on every machine.

## More

- [Specification](../../docs/specs/greyhound.md): all details, and the reasons behind them
- [What happens in a frame](https://thfona.github.io/mutt-engine/internals/frame/), in the wiki
