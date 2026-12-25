# Collie: reflection and serialization

Collie knows every type by its name. A type is described once, and this description serves scene files, the Inspector, Lua, the generated reference, and the tools for AI assistants.

## What is in it

| Header | Contents |
|---|---|
| `registry.h` | `TypeRegistry`, where modules describe their components, events, services, structs, and enums. `Attr` adds ranges, tooltips, and names for the editor |
| `value.h` | `Value`, the content of a JSON or MessagePack file |
| `serialize.h` | Turns objects into values and back |
| `migrations.h` | Changes files of older versions when they are read |
| `var.h`, `aliases.h` | Values of any registered type, and earlier names of layers and tags |

## How to use it

```cpp
void describeLamp(collie::TypeRegistry& registry) {
    registry.component<Lamp>("Lamp")
        .description("Gives light until its battery is empty.")
        .property("battery", &Lamp::battery, &Lamp::setBattery, collie::Attr::min(0), collie::Attr::max(100),
                  collie::Attr::tooltip("In percent"))
        .method("switchOff", &Lamp::switchOff, {}, "Saves the battery.");
}
```

This is all that is needed for a `Lamp` in scenes, in the editor, and in scripts. A module does this in `registerTypes`.

## More

- [Specification](../../docs/specs/collie.md): all details, and the reasons behind them
- [Objects, scenes, and types](https://thfona.github.io/mutt-engine/internals/objects/), in the wiki
- [C++ modules](https://thfona.github.io/mutt-engine/manual/cpp/), in the wiki
