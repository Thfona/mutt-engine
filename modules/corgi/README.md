# Corgi: objects and scenes

Corgi keeps the objects of a game together: GameObjects, their components, the tree they form, scenes, prefabs, and events. Whoever adds something to the engine begins here, because components, systems, and modules are defined in it.

## What is in it

| Header | Contents |
|---|---|
| `component.h` | `Component`, the base class of everything that can be added to an object |
| `game_object.h`, `transform.h` | `GameObject`, with its name, children, and components, and its position |
| `world.h` | `World`, one running game with its scenes, and `System`, for work that happens in every frame |
| `module.h` | `Module`, which adds all of this to the engine, and `MUTT_GAME_MODULE` for the module of a game |
| `events.h` | Messages between components that do not know each other |
| `scene*.h`, `loaded_scene.h`, `prefab*.h` | Loading, editing, and writing scenes and prefabs |

## How to use it

```cpp
class Spinner final : public corgi::Component {
protected:
    corgi::Callbacks callbacks() const override { return corgi::Callbacks::Update; }
    void OnUpdate(float dt) override {
        angle_ += 90.0f * dt;
        transform().setRotation(angle_);
    }

private:
    float angle_ = 0.0f;
};
```

The sample [`cpp_module`](../../samples/cpp_module/README.md) is a game with such a component. Keep a `Handle` to other objects, and never a pointer, because they can be destroyed at any time.

## More

- [Specification](../../docs/specs/corgi.md): all details, and the reasons behind them
- [Objects, scenes, and types](https://thfona.github.io/mutt-engine/internals/objects/), in the wiki
- [Scenes and prefabs](https://thfona.github.io/mutt-engine/manual/scenes/), in the wiki
- [C++ modules](https://thfona.github.io/mutt-engine/manual/cpp/), in the wiki
