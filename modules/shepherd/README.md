# Shepherd: editor

Shepherd is the editor, in which most of a game is made.

It has two parts. `mutt_shepherd` is everything that can be done with a project, without a window: open documents, commands, undo, the running game. `mutt_shepherd_ui` shows it with Dear ImGui. The first part is therefore easy to test, and [Kelpie](../kelpie/README.md) uses it to change projects for AI assistants.

## What is in it

| Place | Contents |
|---|---|
| `src` | `Document`, the open scene or prefab with its `History`. `CommandScope`, through which every change goes. Tools for tiles, prefabs, assets, and exports |
| `ui` | One file for each panel, the start screen, and the windows for settings |
| `app` | The program `shepherd` |
| `resources` | Fonts and the icon |

## How to use it

```text
shepherd [--project <folder>]
```

The [wiki](https://thfona.github.io/mutt-engine/manual/editor/) explains the panels. In C++, a change is one command that can be undone:

```cpp
Result<void> rename(shepherd::Document& document, Id64 object, const std::string& name) {
    shepherd::CommandScope edit(document, "Rename");
    edit.object(object).set("name", name);
    return edit.commit();
}
```

A game can add its own controls to the Inspector. See `editor_module.h`, and the sample [`cpp_module`](../../samples/cpp_module/README.md).

Most tests need no window. Those with the label `gpu` draw the editor, and compare it with pictures.

## More

- [Specification](../../docs/specs/shepherd.md): all details, and the reasons behind them
- [The editor](https://thfona.github.io/mutt-engine/manual/editor/), in the wiki
