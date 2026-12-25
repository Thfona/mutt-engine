# The engine library

`mutt_engine` puts the [modules](../modules) together. Every program links it: the player, the editor, the export, and the program for AI assistants.

## What is in it

| Header | Contents |
|---|---|
| `engine.h` | `Engine`, which starts all modules in the right order, and makes worlds |
| `project.h` | `Project`, the file `project.mutt` |
| `check.h` | Loads every asset of a project, to find those that do not work |
| `window_settings.h` | The window section of a project |
| `version.h` | The version of the engine |

## How to use it

Games do not need it directly, because `mutt_add_game` makes their programs. This is what those do:

```cpp
Result<void> runOneSecond(newfoundland::Platform& platform, Project project) {
    EngineOptions options;
    options.project = std::move(project);
    MUTT_TRY_ASSIGN(const std::unique_ptr<Engine> engine, Engine::create(platform, std::move(options)));
    const std::unique_ptr<corgi::World> world = engine->createWorld();
    MUTT_TRY(world->loadScene(engine->project().startScene));
    for (int frame = 0; frame < 60; ++frame) {
        engine->loop().update(*world, 1.0 / 60.0);
    }
    return {};
}
```

## More

- [Specification](../docs/specs/mutt.md): how the modules fit together, and the rules for all of them
- [Inside the engine](https://thfona.github.io/mutt-engine/internals/), in the wiki
